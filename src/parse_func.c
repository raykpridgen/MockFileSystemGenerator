#define _POSIX_C_SOURCE 200809L
#include "parse.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------------------- */
/* Help handler (calls print_usage and exit(0); never returns)                */
/* --------------------------------------------------------------------------- */

int mfsg_parse_help(int argc, char *argv[], parse_args_t *args)
{
    (void)argc;
    (void)argv;
    (void)args;
    print_usage();
    exit(0);
    return 0;
}

/* --------------------------------------------------------------------------- */
/* Option handlers: int fn(int argc, char *argv[], parse_args_t *args)        */
/* --------------------------------------------------------------------------- */

int mfsg_parse_root(int argc, char *argv[], parse_args_t *args)
{
    if (argc < 2 || argv[1] == NULL || argv[1][0] == '\0')
        return -1;
    if (args->root_directory != NULL)
        free(args->root_directory);
    args->root_directory = strdup(argv[1]);
    return args->root_directory != NULL ? 0 : -1;
}

int mfsg_parse_depth(int argc, char *argv[], parse_args_t *args)
{
    if (argc < 3 || argv[1] == NULL || argv[2] == NULL)
        return -1;
    int min = 0, max = 0;
    if (parse_int(argv[1], &min) != 0 || parse_int(argv[2], &max) != 0)
        return -1;
    if (min < 0 || max < 0 || min > max)
        return -1;
    args->min_depth = min;
    args->max_depth = max;
    return 0;
}

int mfsg_parse_size(int argc, char *argv[], parse_args_t *args)
{
    if (argc < 2 || argv[1] == NULL)
        return -1;
    int val = 0;
    if (parse_int_bounded(argv[1], &val, 0, INT_MAX) != 0)
        return -1;
    args->max_size = val;
    return 0;
}

int mfsg_parse_users(int argc, char *argv[], parse_args_t *args)
{
    if (argc < 2 || argv[1] == NULL)
        return -1;
    int val = 0;
    if (parse_int_bounded(argv[1], &val, 1, INT_MAX) != 0)
        return -1;
    args->users = val;
    return 0;
}

int mfsg_parse_groups(int argc, char *argv[], parse_args_t *args)
{
    if (argc < 2 || argv[1] == NULL)
        return -1;
    int val = 0;
    if (parse_int_bounded(argv[1], &val, 1, INT_MAX) != 0)
        return -1;
    args->groups = val;
    return 0;
}

int mfsg_parse_distribution(int argc, char *argv[], parse_args_t *args)
{
    if (argc < 2 || argv[1] == NULL || argv[1][0] == '\0')
        return -1;
    if (args->distribution_file != NULL)
        free(args->distribution_file);
    args->distribution_file = strdup(argv[1]);
    return args->distribution_file != NULL ? 0 : -1;
}

int mfsg_parse_clear(int argc, char *argv[], parse_args_t *args)
{
    (void)argc;
    (void)argv;
    args->clear = 1;
    return 0;
}

int mfsg_parse_verbose(int argc, char *argv[], parse_args_t *args)
{
    (void)argc;
    (void)argv;
    args->verbose = 1;
    return 0;
}

int mfsg_parse_dry_run(int argc, char *argv[], parse_args_t *args)
{
    (void)argc;
    (void)argv;
    args->dry_run = 1;
    return 0;
}
