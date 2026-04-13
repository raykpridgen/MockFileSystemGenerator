#ifndef MFSG_ST_H
#define MFSG_ST_H

#include "mfsg_common.h"
#include "mfsg_distribution.h"

/* Static tree node metadata */
typedef struct st_node {
    char *name;
    time_t mtime;
    time_t atime;
    int size;  /* If dir: number of children; if file: size in bytes; if symlink: 0 */
    char *extension;
    int mode;
    int uid;
    int gid;
    char type;  /* 'd' dir, 'f' file, 'l' symlink */
    struct st_node *symlink;   /* Target node (symlinks only) */
    struct st_node *parent;
    struct st_node *first_child;
    struct st_node *next_sibling;
} st_node_t;

/* Static user to group mapping (one primary gid per user) */
typedef struct st_user_group {
    int uid;
    int gid;
} st_user_group_t;

/* Static tree metadata */
typedef struct st_tree {
    struct st_node *root;
    int files;
    int dirs;
    int symlinks;
    int total_size;
    int max_size;
    int min_depth;
    int max_depth;
    int *uids;
    int *gids;
    struct st_user_group *user_group_map;
    int num_users;
    int num_groups;
    time_t time_start;
    time_t time_end;
    struct st_node **target_list;  /* Nodes that can be symlink targets (files/dirs) */
    int num_targets;
    int cap_targets;
    dst_state_t *dstate;  /* Loaded distributions; used by dst_sample_* during populate */
} st_tree_t;

/* st: static tree */
void st_push_target(st_tree_t *td_tree, st_node_t *node);
void st_populate_dir_children(st_tree_t *td_tree, st_node_t *parent, int depth);
char *st_build_path_to_node(const char *root_path, st_node_t *node);

#endif /* MFSG_ST_H */
