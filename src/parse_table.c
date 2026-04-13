#include "parse.h"
#include <stddef.h>

#define NULL_EXT_HELP { NULL, NULL, NULL, NULL, NULL }

struct mfsg_func mfsg_parse_table[] = {
    {
        "--help", "-h",
        0,
        "  -h, --help           Show argument / flag options\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_help
    },
    {
        "--root", NULL,
        1,
        "  --root <directory>   Root directory for the generated file system (required)\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_root
    },
    {
        "--depth", NULL,
        2,
        "  --depth <min> <max>  Min and max depth of the directory tree\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_depth
    },
    {
        "--size", NULL,
        1,
        "  --size <max_size>    Maximum total size in bytes of the file system\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_size
    },
    {
        "--users", NULL,
        1,
        "  --users <num>        Number of distinct users (UIDs)\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_users
    },
    {
        "--groups", NULL,
        1,
        "  --groups <num>       Number of distinct groups (GIDs)\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_groups
    },
    {
        "--distribution", NULL,
        1,
        "  --distribution <file> Path to distribution file (default: dist.dat)\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_distribution
    },
    {
        "--clear", NULL,
        0,
        "  --clear              Remove existing tree at root before generating\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_clear
    },
    {
        "--verbose", "-v",
        0,
        "  -v, --verbose        Verbose output\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_verbose
    },
    {
        "--dry-run", NULL,
        0,
        "  --dry-run            Build tree in memory only; do not write to disk\n",
        NULL_EXT_HELP,
        0,
        mfsg_parse_dry_run
    },
};

const int mfsg_parse_table_len = sizeof(mfsg_parse_table) / sizeof(mfsg_parse_table[0]);
