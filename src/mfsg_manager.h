#ifndef MFSG_MANAGER_H
#define MFSG_MANAGER_H

#include "mfsg_worker.h"
#include "mfsg_static_tree.h"
#include <stdint.h>

/* =========================================================================== */
/* Node collection: wraps an array of node pointers with batch metadata        */
/* =========================================================================== */

typedef struct {
    st_node_t **nodes;
    int          count;
    int          capacity;
    int64_t      total_size;    /* cumulative byte size of all collected nodes */
} node_collection_t;

/* =========================================================================== */
/* Manager context: owns the full parallel-generation pipeline                 */
/* =========================================================================== */

typedef struct {
    st_tree_t       *td_tree;
    const char      *root_path;
    int              num_threads;
    uint64_t         master_seed;

    node_collection_t files;
    node_collection_t symlinks;

    work_queue_t     queue;
    worker_t        *workers;

    int              errors;        /* verification error count */
} mgr_ctx_t;

/* =========================================================================== */
/* Manager lifecycle                                                           */
/* =========================================================================== */

/**
 * Initialize the manager context (allocate collections, queue, workers).
 * Workers are seeded deterministically from master_seed.
 */
int  mgr_init(mgr_ctx_t *ctx, st_tree_t *td_tree, const char *root_path,
              int num_threads, uint64_t master_seed);

/**
 * Phase 1 - Create the full directory skeleton with open permissions (0777),
 *           collecting file and symlink nodes into their respective arrays.
 */
int  mgr_create_skeleton(mgr_ctx_t *ctx);

/**
 * Spawn worker threads (called once, workers persist across file & symlink phases).
 */
int  mgr_spawn_workers(mgr_ctx_t *ctx);

/**
 * Phase 2 - Partition file collection into size-balanced batches,
 *           enqueue, and wait for workers to finish.
 */
int  mgr_process_files(mgr_ctx_t *ctx);

/**
 * Phase 3 - Partition symlink collection into count-balanced batches,
 *           enqueue, and wait for workers to finish.
 *           Implicitly acts as the barrier: only called after files complete.
 */
int  mgr_process_symlinks(mgr_ctx_t *ctx);

/**
 * Signal shutdown and join all worker threads.
 */
void mgr_stop_workers(mgr_ctx_t *ctx);

/**
 * Phase 4 - Walk the static tree, verify the on-disk structure, correct
 *           permissions/timestamps to match the static tree.
 *           Returns the number of verification errors.
 */
int  mgr_finalize_metadata(mgr_ctx_t *ctx);

/**
 * Write a generation report file next to the root directory.
 */
int  mgr_write_report(mgr_ctx_t *ctx);

/**
 * Top-level entry point: runs all phases in order.
 */
int  mgr_run(mgr_ctx_t *ctx);

/**
 * Free all resources owned by the manager context.
 */
void mgr_cleanup(mgr_ctx_t *ctx);

#endif /* MFSG_MANAGER_H */
