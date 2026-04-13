#include "mfsg_manager.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>
#include <utime.h>
#include <time.h>
#include <inttypes.h>
#include <libgen.h>

/* =========================================================================== */
/* Node-collection helpers                                                     */
/* =========================================================================== */

static int nc_init(node_collection_t *nc, int initial_cap)
{
    nc->nodes = (st_node_t **)malloc(sizeof(st_node_t *) * (size_t)initial_cap);
    if (nc->nodes == NULL)
        return -1;
    nc->count      = 0;
    nc->capacity   = initial_cap;
    nc->total_size = 0;
    return 0;
}

static int nc_push(node_collection_t *nc, st_node_t *node)
{
    if (nc->count >= nc->capacity) {
        int new_cap = nc->capacity * 2;
        st_node_t **p = (st_node_t **)realloc(
            nc->nodes, sizeof(st_node_t *) * (size_t)new_cap);
        if (p == NULL)
            return -1;
        nc->nodes    = p;
        nc->capacity = new_cap;
    }
    nc->nodes[nc->count++] = node;
    if (node->type == 'f')
        nc->total_size += node->size;
    return 0;
}

static void nc_free(node_collection_t *nc)
{
    free(nc->nodes);
    nc->nodes      = NULL;
    nc->count      = 0;
    nc->capacity   = 0;
    nc->total_size = 0;
}

/* =========================================================================== */
/* Skeleton pass (Phase 1)                                                     */
/*   DFS: mkdir with open permissions, collect files & symlinks                */
/* =========================================================================== */

static void skeleton_dfs(mgr_ctx_t *ctx, st_node_t *node,
                         const char *parent_path)
{
    if (node == NULL)
        return;

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", parent_path, node->name);

    if (node->type == 'd') {
        /* Create directory with fully open permissions so workers
         * can create files inside without restriction. */
        if (mkdir(path, 0777) != 0 && errno != EEXIST)
            perror(path);
        for (st_node_t *c = node->first_child; c != NULL; c = c->next_sibling)
            skeleton_dfs(ctx, c, path);
    } else if (node->type == 'f') {
        nc_push(&ctx->files, node);
    } else if (node->type == 'l') {
        nc_push(&ctx->symlinks, node);
    }
}

/* =========================================================================== */
/* Metadata pass (Phase 4)                                                     */
/*   DFS: verify on-disk structure, correct permissions & timestamps           */
/* =========================================================================== */

static void metadata_dfs(mgr_ctx_t *ctx, st_node_t *node,
                         const char *parent_path)
{
    if (node == NULL)
        return;

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", parent_path, node->name);

    struct stat sb;
    if (lstat(path, &sb) != 0) {
        fprintf(stderr, "verify: missing %s\n", path);
        ctx->errors++;
        return;
    }

    /* Verify node type */
    if (node->type == 'd' && !S_ISDIR(sb.st_mode)) {
        fprintf(stderr, "verify: expected dir: %s\n", path);
        ctx->errors++;
    } else if (node->type == 'f' && !S_ISREG(sb.st_mode)) {
        fprintf(stderr, "verify: expected file: %s\n", path);
        ctx->errors++;
    } else if (node->type == 'l' && !S_ISLNK(sb.st_mode)) {
        fprintf(stderr, "verify: expected symlink: %s\n", path);
        ctx->errors++;
    }

    /* Verify file size */
    if (node->type == 'f' && (int64_t)sb.st_size != (int64_t)node->size) {
        fprintf(stderr, "verify: size mismatch %s (expected %d, got %ld)\n",
                path, node->size, (long)sb.st_size);
        ctx->errors++;
    }

    /* Correct permissions (symlink perms are not meaningful) */
    if (node->type != 'l') {
        if (chmod(path, (mode_t)node->mode) != 0)
            perror(path);
    }

    /* Correct timestamps */
    if (node->type != 'l') {
        struct utimbuf ut;
        ut.actime  = node->atime;
        ut.modtime = node->mtime;
        utime(path, &ut);
    }

    /* Recurse into directory children */
    if (node->type == 'd') {
        for (st_node_t *c = node->first_child; c != NULL; c = c->next_sibling)
            metadata_dfs(ctx, c, path);
    }
}

/* =========================================================================== */
/* Public API                                                                  */
/* =========================================================================== */

int mgr_init(mgr_ctx_t *ctx, st_tree_t *td_tree, const char *root_path,
             int num_threads, uint64_t master_seed)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->td_tree     = td_tree;
    ctx->root_path   = root_path;
    ctx->num_threads = num_threads;
    ctx->master_seed = master_seed;
    ctx->errors      = 0;

    /* Size estimates for the node collections */
    int file_est = td_tree->files   > 0 ? td_tree->files   : 1024;
    int sym_est  = td_tree->symlinks > 0 ? td_tree->symlinks : 256;

    if (nc_init(&ctx->files, file_est) != 0)
        return -1;
    if (nc_init(&ctx->symlinks, sym_est) != 0)
        return -1;

    /* Queue capacity: at most num_threads file batches + num_threads symlink
     * batches will ever be enqueued at one time (files drain before symlinks
     * are submitted), but add headroom. */
    int queue_cap = num_threads * 2 + 4;
    if (wq_init(&ctx->queue, queue_cap) != 0)
        return -1;

    /* Allocate and seed workers deterministically from master_seed */
    ctx->workers = (worker_t *)malloc(sizeof(worker_t) * (size_t)num_threads);
    if (ctx->workers == NULL)
        return -1;

    pcg32_random_t seed_rng;
    pcg32_srandom_r(&seed_rng, master_seed, 0xDEADBEEFCAFEBABEULL);

    for (int i = 0; i < num_threads; i++) {
        ctx->workers[i].id        = i;
        ctx->workers[i].queue     = &ctx->queue;
        ctx->workers[i].root_path = root_path;

        /* Two 32-bit draws → one 64-bit seed; two more → stream id */
        uint64_t wseed = ((uint64_t)pcg32_random_r(&seed_rng) << 32)
                       | pcg32_random_r(&seed_rng);
        uint64_t wseq  = ((uint64_t)pcg32_random_r(&seed_rng) << 32)
                       | pcg32_random_r(&seed_rng);
        pcg32_srandom_r(&ctx->workers[i].rng, wseed, wseq);
    }

    return 0;
}

/* --------------------------------------------------------------------------- */

int mgr_create_skeleton(mgr_ctx_t *ctx)
{
    /* Create root directory with open permissions */
    if (mkdir(ctx->root_path, 0777) != 0 && errno != EEXIST) {
        perror("mgr_create_skeleton: mkdir root");
        return -1;
    }

    /* DFS: create dirs, collect files & symlinks */
    for (st_node_t *c = ctx->td_tree->root->first_child; c != NULL;
         c = c->next_sibling)
        skeleton_dfs(ctx, c, ctx->root_path);

    return 0;
}

/* --------------------------------------------------------------------------- */

int mgr_spawn_workers(mgr_ctx_t *ctx)
{
    for (int i = 0; i < ctx->num_threads; i++) {
        if (pthread_create(&ctx->workers[i].thread, NULL,
                           worker_thread, &ctx->workers[i]) != 0) {
            perror("mgr_spawn_workers: pthread_create");
            return -1;
        }
    }
    return 0;
}

/* --------------------------------------------------------------------------- */

int mgr_process_files(mgr_ctx_t *ctx)
{
    if (ctx->files.count == 0)
        return 0;

    /* Partition file array into size-balanced batches.
     * Target: total_size / num_threads bytes per batch. */
    int64_t target = ctx->files.total_size / ctx->num_threads;
    if (target <= 0)
        target = 1;

    int   start = 0;
    int64_t acc = 0;

    for (int i = 0; i < ctx->files.count; i++) {
        acc += ctx->files.nodes[i]->size;

        int is_last       = (i == ctx->files.count - 1);
        int reached_limit = (acc >= target);

        if (reached_limit || is_last) {
            work_batch_t *b = (work_batch_t *)malloc(sizeof(work_batch_t));
            if (b == NULL)
                return -1;
            b->type       = BATCH_FILES;
            b->nodes      = ctx->files.nodes;
            b->start      = start;
            b->end        = i + 1;
            b->total_size = acc;

            wq_enqueue(&ctx->queue, b);
            start = i + 1;
            acc   = 0;
        }
    }

    /* Block until every file batch has been processed. */
    wq_wait_all_done(&ctx->queue);
    return 0;
}

/* --------------------------------------------------------------------------- */

int mgr_process_symlinks(mgr_ctx_t *ctx)
{
    if (ctx->symlinks.count == 0)
        return 0;

    /* Partition symlinks evenly by count across threads. */
    int per = ctx->symlinks.count / ctx->num_threads;
    if (per <= 0)
        per = 1;

    int start = 0;
    for (int t = 0; t < ctx->num_threads && start < ctx->symlinks.count; t++) {
        int end = (t == ctx->num_threads - 1)
                      ? ctx->symlinks.count
                      : start + per;
        if (end > ctx->symlinks.count)
            end = ctx->symlinks.count;

        work_batch_t *b = (work_batch_t *)malloc(sizeof(work_batch_t));
        if (b == NULL)
            return -1;
        b->type       = BATCH_SYMLINKS;
        b->nodes      = ctx->symlinks.nodes;
        b->start      = start;
        b->end        = end;
        b->total_size = 0;

        wq_enqueue(&ctx->queue, b);
        start = end;
    }

    /* Block until every symlink batch has been processed. */
    wq_wait_all_done(&ctx->queue);
    return 0;
}

/* --------------------------------------------------------------------------- */

void mgr_stop_workers(mgr_ctx_t *ctx)
{
    wq_shutdown(&ctx->queue);
    for (int i = 0; i < ctx->num_threads; i++)
        pthread_join(ctx->workers[i].thread, NULL);
}

/* --------------------------------------------------------------------------- */

int mgr_finalize_metadata(mgr_ctx_t *ctx)
{
    ctx->errors = 0;

    /* Correct root directory permissions */
    if (chmod(ctx->root_path, (mode_t)ctx->td_tree->root->mode) != 0)
        perror(ctx->root_path);

    /* Walk the full tree */
    for (st_node_t *c = ctx->td_tree->root->first_child; c != NULL;
         c = c->next_sibling)
        metadata_dfs(ctx, c, ctx->root_path);

    return ctx->errors;
}

/* --------------------------------------------------------------------------- */

int mgr_write_report(mgr_ctx_t *ctx)
{
    /* Place report next to root directory (in the parent folder). */
    char *root_copy = strdup(ctx->root_path);
    if (root_copy == NULL)
        return -1;
    char *parent = dirname(root_copy);

    char report_path[PATH_MAX];
    snprintf(report_path, sizeof(report_path), "%s/mfsg_report.txt", parent);
    free(root_copy);

    FILE *fp = fopen(report_path, "w");
    if (fp == NULL) {
        perror("mgr_write_report: fopen");
        return -1;
    }

    fprintf(fp, "=== MFSG Generation Report ===\n\n");

    /* Parameters ----------------------------------------------------------- */
    fprintf(fp, "Parameters:\n");
    fprintf(fp, "  Root directory:  %s\n", ctx->root_path);
    fprintf(fp, "  Min depth:       %d\n", ctx->td_tree->min_depth);
    fprintf(fp, "  Max depth:       %d\n", ctx->td_tree->max_depth);
    fprintf(fp, "  Max size:        %d bytes\n", ctx->td_tree->max_size);
    fprintf(fp, "  Users:           %d\n", ctx->td_tree->num_users);
    fprintf(fp, "  Groups:          %d\n", ctx->td_tree->num_groups);
    fprintf(fp, "  Master seed:     %" PRIu64 "\n", ctx->master_seed);
    fprintf(fp, "  Threads:         %d\n", ctx->num_threads);
    fprintf(fp, "\n");

    /* Results -------------------------------------------------------------- */
    fprintf(fp, "Results:\n");
    fprintf(fp, "  Directories:     %d\n", ctx->td_tree->dirs);
    fprintf(fp, "  Files:           %d\n", ctx->td_tree->files);
    fprintf(fp, "  Symlinks:        %d\n", ctx->td_tree->symlinks);
    fprintf(fp, "  Total size:      %d bytes\n", ctx->td_tree->total_size);
    fprintf(fp, "\n");

    /* Distribution modes --------------------------------------------------- */
    if (ctx->td_tree->dstate != NULL) {
        dst_state_t *ds = ctx->td_tree->dstate;
        fprintf(fp, "Distribution modes:\n");
        fprintf(fp, "  Degree:          %s\n", ds->degree_mode);
        fprintf(fp, "  Type:            %s\n", ds->type_mode);
        fprintf(fp, "  Size:            %s\n", ds->size_mode);
        fprintf(fp, "  Permissions:     %s\n", ds->perm_mode);
        fprintf(fp, "  File types:      %s\n", ds->filetypes_mode);
        fprintf(fp, "\n");
    }

    /* Batch info ----------------------------------------------------------- */
    fprintf(fp, "Batch info:\n");
    fprintf(fp, "  Files collected: %d\n", ctx->files.count);
    fprintf(fp, "  File bytes:      %" PRId64 "\n", ctx->files.total_size);
    fprintf(fp, "  Symlinks:        %d\n", ctx->symlinks.count);
    fprintf(fp, "\n");

    /* Verification --------------------------------------------------------- */
    fprintf(fp, "Verification:\n");
    fprintf(fp, "  Errors:          %d\n", ctx->errors);
    fprintf(fp, "  Status:          %s\n",
            ctx->errors == 0 ? "PASS" : "FAIL");

    fclose(fp);
    return 0;
}

/* =========================================================================== */
/* Top-level runner                                                            */
/* =========================================================================== */

int mgr_run(mgr_ctx_t *ctx)
{
    int rc;

    /* Phase 1: directory skeleton + collect files/symlinks */
    rc = mgr_create_skeleton(ctx);
    if (rc != 0) {
        fprintf(stderr, "mgr_run: skeleton creation failed\n");
        return rc;
    }

    /* Spawn worker threads (persist across file & symlink phases) */
    rc = mgr_spawn_workers(ctx);
    if (rc != 0) {
        fprintf(stderr, "mgr_run: worker spawn failed\n");
        return rc;
    }

    /* Phase 2: file creation (parallel, size-balanced batches) */
    rc = mgr_process_files(ctx);
    if (rc != 0) {
        fprintf(stderr, "mgr_run: file processing failed\n");
        mgr_stop_workers(ctx);
        return rc;
    }

    /* ---- Implicit barrier: all files exist before symlinks begin ---- */

    /* Phase 3: symlink creation (parallel, count-balanced batches) */
    rc = mgr_process_symlinks(ctx);
    if (rc != 0) {
        fprintf(stderr, "mgr_run: symlink processing failed\n");
        mgr_stop_workers(ctx);
        return rc;
    }

    /* Shut down worker threads */
    mgr_stop_workers(ctx);

    /* Phase 4: verify structure & correct permissions/timestamps */
    int errors = mgr_finalize_metadata(ctx);
    if (errors > 0)
        fprintf(stderr, "mgr_run: %d verification error(s)\n", errors);

    /* Write report next to root directory */
    mgr_write_report(ctx);

    return errors;
}

/* =========================================================================== */

void mgr_cleanup(mgr_ctx_t *ctx)
{
    nc_free(&ctx->files);
    nc_free(&ctx->symlinks);
    wq_destroy(&ctx->queue);
    free(ctx->workers);
    ctx->workers = NULL;
}
