#ifndef MFSG_MFSG_H
#define MFSG_MFSG_H

#include "mfsg_static_tree.h"

/* mfsg: mock file system generator */
void mfsg_clear_tree(char *root_directory);
void mfsg_map_uids_to_gids(st_tree_t *td_tree, int users, int groups);
void mfsg_populate_static_tree(st_tree_t *td_tree, int min_depth, int max_depth, int max_size, int users, int groups, dst_state_t *dstate);
void mfsg_generate_tree(st_tree_t *td_tree, const char *root_path);
void mfsg_generate_tree_worker(st_node_t *node, const char *parent_path, const char *root_path);

#endif /* MFSG_MFSG_H */
