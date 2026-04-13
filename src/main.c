#include "parse.h"
#include "mfsg.h"
#include "mfsg_manager.h"
#include "mfsg_distribution.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MFSG_DEFAULT_THREADS  4
#define MFSG_DEFAULT_SEED     42

int main(int argc, char *argv[])
{
    /* ------------------------------------------------------------------ */
    /* Parse command-line arguments                                       */
    /* ------------------------------------------------------------------ */
    parse_args_t args = parse_args(argc, argv);

    if (args.root_directory == NULL) {
        fprintf(stderr, "mfsg: --root is required\n\n");
        print_usage();
        return 1;
    }

    /* Sensible defaults for anything the user didn't supply */
    if (args.min_depth == 0 && args.max_depth == 0)
        args.max_depth = 4;
    if (args.users == 0)
        args.users = 3;
    if (args.groups == 0)
        args.groups = 2;

    /* ------------------------------------------------------------------ */
    /* Load distribution file                                             */
    /* ------------------------------------------------------------------ */
    const char *dist_path = args.distribution_file
                                ? args.distribution_file
                                : MFSG_DIST_FILE;
    dst_state_t *dstate = dst_load(dist_path);
    if (dstate == NULL) {
        fprintf(stderr, "mfsg: warning: could not load %s (%s); "
                        "using built-in defaults\n",
                dist_path, dst_get_error(dstate));
    }

    /* ------------------------------------------------------------------ */
    /* Optionally clear existing tree                                     */
    /* ------------------------------------------------------------------ */
    if (args.clear)
        mfsg_clear_tree(args.root_directory);

    /* ------------------------------------------------------------------ */
    /* Build the in-memory static tree                                    */
    /* ------------------------------------------------------------------ */
    st_tree_t td_tree;
    memset(&td_tree, 0, sizeof(td_tree));

    mfsg_populate_static_tree(&td_tree,
                              args.min_depth,
                              args.max_depth,
                              args.max_size,
                              args.users,
                              args.groups,
                              dstate);

    if (args.verbose) {
        printf("Static tree built:\n");
        printf("  Directories: %d\n", td_tree.dirs);
        printf("  Files:       %d\n", td_tree.files);
        printf("  Symlinks:    %d\n", td_tree.symlinks);
        printf("  Total size:  %d bytes\n", td_tree.total_size);
    }

    /* ------------------------------------------------------------------ */
    /* Materialize to disk (parallel manager/worker pipeline)             */
    /* ------------------------------------------------------------------ */
    if (!args.dry_run) {
        int num_threads = MFSG_DEFAULT_THREADS;
        uint64_t seed   = MFSG_DEFAULT_SEED;

        mgr_ctx_t ctx;
        if (mgr_init(&ctx, &td_tree, args.root_directory,
                     num_threads, seed) != 0) {
            fprintf(stderr, "mfsg: manager init failed\n");
            dst_free(dstate);
            return 1;
        }

        int rc = mgr_run(&ctx);

        if (args.verbose) {
            printf("Generation complete. Errors: %d\n", ctx.errors);
            printf("Report written next to %s\n", args.root_directory);
        }

        mgr_cleanup(&ctx);

        if (rc != 0) {
            dst_free(dstate);
            return 1;
        }
    } else {
        if (args.verbose)
            printf("Dry run: skipping disk writes.\n");
    }

    /* ------------------------------------------------------------------ */
    /* Cleanup                                                            */
    /* ------------------------------------------------------------------ */
    dst_free(dstate);
    return 0;
}
