#include "parse.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------------------- */
/* Defaults and usage                                                          */
/* --------------------------------------------------------------------------- */

void print_usage(void)
{
    printf("Mock File System Generator\n");
    printf("Usage: mfsg [OPTIONS]\n\n");
    printf("Options:\n");
    for (int k = 0; k < mfsg_parse_table_len; k++)
        printf("%s", mfsg_parse_table[k].help);
}

/* --------------------------------------------------------------------------- */
/* Helpers (used by parse_func.c)                                              */
/* --------------------------------------------------------------------------- */

int parse_int(const char *s, int *out)
{
    if (s == NULL || *s == '\0')
        return -1;
    char *end = NULL;
    long n = strtol(s, &end, 10);
    if (end == s || *end != '\0' || n < INT_MIN || n > INT_MAX)
        return -1;
    *out = (int)n;
    return 0;
}

int parse_int_bounded(const char *s, int *out, int low, int high)
{
    int val = 0;
    if (parse_int(s, &val) != 0)
        return -1;
    if (val < low || val > high)
        return -1;
    *out = val;
    return 0;
}

/* --------------------------------------------------------------------------- */
/* Main parser (table-driven)                                                  */
/* --------------------------------------------------------------------------- */

parse_args_t parse_args(int argc, char *argv[])
{
    parse_args_t args;
    args.root_directory = NULL;
    args.min_depth = 0;
    args.max_depth = 0;
    args.max_size = 0;
    args.users = 0;
    args.groups = 0;
    args.distribution_file = NULL;
    args.clear = 0;
    args.verbose = 0;
    args.dry_run = 0;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (arg == NULL)
            continue;

        int found = 0;
        for (int k = 0; k < mfsg_parse_table_len; k++) {
            struct mfsg_func *ent = &mfsg_parse_table[k];
            int match = (strcmp(arg, ent->name) == 0) ||
                (ent->alt != NULL && strcmp(arg, ent->alt) == 0);
            if (!match)
                continue;

            found = 1;

            /* Help exits immediately; no args required */
            if (strcmp(ent->name, "--help") == 0) {
                ent->fn(argc - i, argv + i, &args);
                /* never returns */
            }

            if (i + ent->nargs >= argc) {
                fprintf(stderr, "mfsg: %s requires %d argument(s)\n", ent->name, ent->nargs);
                exit(1);
            }

            int ret = ent->fn(argc - i, argv + i, &args);
            if (ret != 0) {
                fprintf(stderr, "mfsg: invalid value for %s\n", ent->name);
                exit(1);
            }

            i += ent->nargs;
            break;
        }

        if (!found) {
            fprintf(stderr, "mfsg: unknown option '%s'\n", arg);
            fprintf(stderr, "Try 'mfsg --help' for more information.\n");
            exit(1);
        }
    }

    return args;
}
