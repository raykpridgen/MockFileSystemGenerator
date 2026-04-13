#ifndef PARSE_H
#define PARSE_H

#include "mfsg_common.h"
#include <stdint.h>

#define MFSG_EXT_HELP_LINES 5

/* Parsed arguments for mfsg */
typedef struct {
    char *root_directory;
    int min_depth;
    int max_depth;
    int max_size;
    int users;
    int groups;
    char *distribution_file;
    int clear;    /* 1 = clear tree before generating */
    int verbose; /* 1 = verbose output */
    int dry_run; /* 1 = do not write to disk */
} parse_args_t;

/* Callback: 0 = success, -1 = error; help handler calls print_usage() and exit(0). */
typedef int (*mfsg_parse_fn)(int argc, char *argv[], parse_args_t *args);

struct mfsg_func {
    const char *name;       /* primary option name, e.g. "--root" */
    const char *alt;         /* alternate name, e.g. "-h" for "--help", or NULL */
    int nargs;               /* number of arguments consumed after the option (0, 1, or 2) */
    const char *help;        /* short help string */
    const char *ext_help[MFSG_EXT_HELP_LINES]; /* extended help lines */
    uint32_t flags;
    mfsg_parse_fn fn;
};

/* Option table (defined in parse_table.c) */
extern struct mfsg_func mfsg_parse_table[];
extern const int mfsg_parse_table_len;

/* Table handler functions (defined in parse_func.c) */
int mfsg_parse_help(int argc, char *argv[], parse_args_t *args);
int mfsg_parse_root(int argc, char *argv[], parse_args_t *args);
int mfsg_parse_depth(int argc, char *argv[], parse_args_t *args);
int mfsg_parse_size(int argc, char *argv[], parse_args_t *args);
int mfsg_parse_users(int argc, char *argv[], parse_args_t *args);
int mfsg_parse_groups(int argc, char *argv[], parse_args_t *args);
int mfsg_parse_distribution(int argc, char *argv[], parse_args_t *args);
int mfsg_parse_clear(int argc, char *argv[], parse_args_t *args);
int mfsg_parse_verbose(int argc, char *argv[], parse_args_t *args);
int mfsg_parse_dry_run(int argc, char *argv[], parse_args_t *args);

/* Parse full command line; returns filled struct. Caller must not free strings. */
parse_args_t parse_args(int argc, char *argv[]);

/* Print usage (optionally built from mfsg_parse_table). */
void print_usage(void);

/* Helpers for parse_func.c (implemented in parse.c) */
int parse_int(const char *s, int *out);
int parse_int_bounded(const char *s, int *out, int low, int high);

#endif /* PARSE_H */
