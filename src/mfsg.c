#include "mfsg.h"
#include "mfsg_static_tree.h"
#include "mfsg_distribution.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <utime.h>

/* --------------------------------------------------------------------------- */
/* mfsg: mock file system generator                                            */
/* --------------------------------------------------------------------------- */

/**
 * Recursively remove a tree passed as the name of the root directory
 * If the tree does not exist, return success
 * Return error on permission failure
 */
void mfsg_clear_tree(char *root_directory)
{
    // Nothing passed
    if (root_directory == NULL)
        return;
    
    // Unable to access
    if (access(root_directory, F_OK) != 0)
        return;

    DIR *d = opendir(root_directory);
    if (d == NULL) {
        if (errno == ENOTDIR) {
            if (unlink(root_directory) != 0)
                perror("Failed to remove file");
        } else {
            perror("Failed to open directory");
        }
        return;
    }

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/%s", root_directory, ent->d_name);
        struct stat st;
        if (lstat(path, &st) != 0) {
            perror(path);
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            mfsg_clear_tree(path);
            if (rmdir(path) != 0)
                perror(path);
        } else {
            if (unlink(path) != 0)
                perror(path);
        }
    }
    closedir(d);
    if (rmdir(root_directory) != 0)
        perror("Failed to remove tree");
}

/**
 * Create unique uids and gids, then map each user to a primary group
 * Parameters:
 * td_tree:  Tree Data - struct to hold static tree data
 * users:    Number of unique users
 * groups:   Number of unique groups
 */
void mfsg_map_uids_to_gids(st_tree_t *td_tree, int users, int groups)
{
    if (td_tree == NULL || users <= 0 || groups <= 0)
        return;
    for (int i = 0; i < users; i++)
        td_tree->uids[i] = i;
    for (int i = 0; i < groups; i++)
        td_tree->gids[i] = i;
    for (int i = 0; i < users; i++) {
        td_tree->user_group_map[i].uid = td_tree->uids[i];
        td_tree->user_group_map[i].gid = td_tree->gids[rand() % groups];
    }
}

/**
 * Populate static tree struct using RNG and loaded distributions
 * Recursively call st_populate_dir_children to populate each directory
 * Parameters:
 * td_tree:   Tree Data - struct to hold static tree data
 * min_depth: Minimum depth before allowing leaf dirs
 * max_depth: Maximum depth of the tree
 * max_size:  Maximum byte size of the tree to limit growth (unused in this phase)
 * users:     Number of unique users
 * groups:    Number of unique groups
 * dstate:    Loaded distribution state (from dst_load); if NULL, sampling uses safe defaults
 */
void mfsg_populate_static_tree(
    st_tree_t *td_tree, 
    int min_depth, 
    int max_depth, 
    int max_size, 
    int users, 
    int groups, 
    dst_state_t *dstate
)
{
    if (td_tree == NULL)
        return;
    srand((unsigned)time(NULL));

    td_tree->files = 0;
    td_tree->dirs = 0;
    td_tree->symlinks = 0;
    td_tree->total_size = 0;
    td_tree->max_size = max_size;
    td_tree->min_depth = min_depth;
    td_tree->max_depth = max_depth;
    td_tree->num_users = users;
    td_tree->num_groups = groups;
    td_tree->time_start = time(NULL) - (time_t)(30 * 24 * 60 * 60);
    td_tree->time_end = time(NULL);
    td_tree->num_targets = 0;
    td_tree->cap_targets = 0;
    td_tree->target_list = NULL;
    td_tree->dstate = dstate;

    td_tree->uids = (int *)malloc((size_t)users * sizeof(int));
    td_tree->gids = (int *)malloc((size_t)groups * sizeof(int));
    td_tree->user_group_map = (st_user_group_t *)malloc((size_t)users * sizeof(st_user_group_t));
    if (td_tree->uids == NULL || td_tree->gids == NULL || td_tree->user_group_map == NULL) {
        free(td_tree->uids);
        free(td_tree->gids);
        free(td_tree->user_group_map);
        return;
    }

    mfsg_map_uids_to_gids(td_tree, users, groups);

    td_tree->root = (st_node_t *)malloc(sizeof(st_node_t));
    if (td_tree->root == NULL)
        return;
    memset(td_tree->root, 0, sizeof(st_node_t));
    td_tree->root->type = 'd';
    td_tree->root->name = strdup(".");
    td_tree->root->parent = NULL;
    td_tree->root->first_child = NULL;
    td_tree->root->next_sibling = NULL;
    td_tree->root->size = 0;
    td_tree->root->mode = 0755;
    td_tree->root->uid = 0;
    td_tree->root->gid = 0;
    dst_sample_time(td_tree, &td_tree->root->atime, &td_tree->root->mtime);
    td_tree->dirs = 1;

    st_push_target(td_tree, td_tree->root);
    st_populate_dir_children(td_tree, td_tree->root, 0);
}

/**
 * Materialize static tree to filesystem at root_path
 * Creates dirs, files (with size), and symlinks; sets times and permissions
 * Parameters:
 * td_tree:   Tree Data - populated static tree
 * root_path: Path at which to create the tree
 */
void mfsg_generate_tree(st_tree_t *td_tree, const char *root_path)
{
    if (td_tree == NULL || root_path == NULL)
        return;
    if (td_tree->root == NULL)
        return;
    if (mkdir(root_path, 0755) != 0 && errno != EEXIST) {
        perror("mfsg_generate_tree: mkdir root");
        return;
    }
    for (st_node_t *p = td_tree->root->first_child; p != NULL; p = p->next_sibling)
        mfsg_generate_tree_worker(p, root_path, root_path);
}

/**
 * Create one node on disk: dir (mkdir + recurse), file (creat + write + utime), symlink (symlink)
 * Parameters:
 * node:        Node to materialize
 * parent_path: Full path of parent directory
 * root_path:   Root path of tree (for resolving symlink targets)
 */
void mfsg_generate_tree_worker(st_node_t *node, const char *parent_path, const char *root_path)
{
    if (node == NULL || parent_path == NULL)
        return;
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", parent_path, node->name);

    if (node->type == 'd') {
        if (mkdir(path, (mode_t)node->mode) != 0 && errno != EEXIST)
            perror(path);
        for (st_node_t *p = node->first_child; p != NULL; p = p->next_sibling)
            mfsg_generate_tree_worker(p, path, root_path);
    } else if (node->type == 'f') {
        int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, (mode_t)node->mode);
        if (fd >= 0) {
            char buf[4096];
            memset(buf, 0, sizeof(buf));
            int remain = node->size;
            while (remain > 0) {
                size_t n = (size_t)(remain < (int)sizeof(buf) ? remain : (int)sizeof(buf));
                if (write(fd, buf, n) != (ssize_t)n)
                    break;
                remain -= (int)n;
            }
            close(fd);
            struct utimbuf ut = { .actime = node->atime, .modtime = node->mtime };
            utime(path, &ut);
        } else {
            perror(path);
        }
    } else if (node->type == 'l' && node->symlink != NULL) {
        char *target_path = st_build_path_to_node(root_path, node->symlink);
        if (target_path != NULL) {
            if (symlink(target_path, path) != 0)
                perror(path);
            free(target_path);
        }
    }
}
