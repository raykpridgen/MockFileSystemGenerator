#include "mfsg_static_tree.h"
#include "mfsg_distribution.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* --------------------------------------------------------------------------- */
/* Static tree helpers: push target, create node; public: build path           */
/* --------------------------------------------------------------------------- */

void st_push_target(st_tree_t *td_tree, st_node_t *node)
{
    if (td_tree == NULL || node == NULL)
        return;
    if (td_tree->num_targets >= td_tree->cap_targets) {
        int new_cap = td_tree->cap_targets == 0 ? MFSG_TARGET_LIST_INIT : td_tree->cap_targets * 2;
        st_node_t **p = (st_node_t **)realloc(td_tree->target_list, (size_t)new_cap * sizeof(st_node_t *));
        if (p == NULL)
            return;
        td_tree->target_list = p;
        td_tree->cap_targets = new_cap;
    }
    td_tree->target_list[td_tree->num_targets++] = node;
}

/**
 * Build full path from root_path to node by walking parent pointers
 * Caller must free the returned string
 */
char *st_build_path_to_node(const char *root_path, st_node_t *node)
{
    if (root_path == NULL || node == NULL)
        return NULL;
    char *parts[1024];
    int n = 0;
    st_node_t *cur = node;
    while (cur != NULL && n < 1024) {
        parts[n++] = cur->name;
        cur = cur->parent;
    }
    size_t len = strlen(root_path) + 1;
    for (int i = n - 1; i >= 0; i--)
        len += 1 + strlen(parts[i]);
    char *path = (char *)malloc(len);
    if (path == NULL)
        return NULL;
    strcpy(path, root_path);
    for (int i = n - 1; i >= 0; i--) {
        strcat(path, "/");
        strcat(path, parts[i]);
    }
    return path;
}

/**
 * Create and fill a single node; caller links to parent and pushes to target_list if file/dir
 */
static st_node_t *st_create_node(st_tree_t *td_tree, char type, int depth, int child_index, st_node_t *parent)
{
    // Allocate this node
    st_node_t *node = (st_node_t *)malloc(sizeof(st_node_t));
    if (node == NULL)
        return NULL;
    memset(node, 0, sizeof(st_node_t));

    // Fill node data
    node->type = type;
    node->parent = parent;
    node->first_child = NULL;
    node->next_sibling = NULL;
    node->symlink = NULL;
    node->name = (char *)malloc((size_t)MFSG_NAME_MAX);
    if (node->name == NULL) {
        free(node);
        return NULL;
    }

    // Fill data based on type 
    if (type == 'd') {
        node->size = 0;
        node->extension = NULL;
        node->mode = 0755;
        snprintf(node->name, (size_t)MFSG_NAME_MAX, "folder%d_%d", depth, child_index);
    } else if (type == 'f') {
        node->size = dst_sample_size(td_tree);
        
        // If adding this node would surpass max size
        if (td_tree->total_size + node->size > td_tree->max_size)
        {
            // Only add up to size limit
            node->size = td_tree->max_size - td_tree->total_size;
        }
        const char *ext = dst_sample_extension(td_tree);
        node->extension = ext ? strdup(ext) : NULL;
        snprintf(node->name, (size_t)MFSG_NAME_MAX, "file_%d_%d%s", depth, child_index, ext ? ext : "");
        node->mode = dst_sample_permissions(td_tree);
    } else {
        node->size = 0;
        node->extension = NULL;
        snprintf(node->name, (size_t)MFSG_NAME_MAX, "symlink_%d_%d_%d", depth, child_index, rand() % 10000);
        node->mode = 0777;
    }

    // Sample for user, group, and time info
    node->uid = dst_sample_uid(td_tree);
    node->gid = dst_sample_gid(td_tree);
    dst_sample_time(td_tree, &node->atime, &node->mtime);

    return node;
}

/**
 * Populate children of a directory node at given depth
 * Samples degree and types from loaded dists, enforces min_depth, creates dirs/files/symlinks
 * Parameters:
 * td_tree: Tree Data - struct to hold static tree data
 * parent:  Directory node whose children to generate
 * depth:   Current depth (children will be at this depth for naming)
 */
void st_populate_dir_children(st_tree_t *td_tree, st_node_t *parent, int depth)
{
    // Check for valid pass and depth
    if (td_tree == NULL || parent == NULL || parent->type != 'd')
        return;
    if (depth >= td_tree->max_depth)
        return;
    
    // Skip file creation if size has been reached
    if (td_tree->total_size >= td_tree->max_size)
    {
        return;
    }
    int n_dirs = 0;
    int n_files = 0;
    int n_symlinks = 0;

    // Get a random degree for this level
    int degree = dst_sample_degree(td_tree);

    // For each child in this node
    for (int i = 0; i < degree; i++) {
        // Pick a random type of file
        char t = dst_sample_type(td_tree);
        if (t == 'd')
            n_dirs++;
        else if (t == 'f')
            n_files++;
        else
            n_symlinks++;
    }

    // If there are no folders picked but min depth has not been hit
    if (depth < td_tree->min_depth && n_dirs == 0) {
        // Remove a file for a dir
        n_dirs = 1;
        if (n_files > 0)
            n_files--;
    }

    st_node_t *last_child = NULL;
    int child_index = 0;

    // For each dir in this node
    for (int i = 0; i < n_dirs; i++) {
        // Attach dir as a child
        st_node_t *child = st_create_node(td_tree, 'd', depth, child_index++, parent);
        if (child == NULL)
            continue;
        // Keep track of sequence of children created
        if (last_child == NULL)
            parent->first_child = child;
        else
            last_child->next_sibling = child;
        last_child = child;
        td_tree->dirs++;

        // Push dir to the tree and populate that dir
        st_push_target(td_tree, child);
        st_populate_dir_children(td_tree, child, depth + 1);
    }

    // For each file
    for (int i = 0; i < n_files; i++) {
        // Skip file creation if size has been reached
        if (td_tree->total_size >= td_tree->max_size)
        {
            break;
        }
        // Create the file
        st_node_t *child = st_create_node(td_tree, 'f', depth, child_index++, parent);
        if (child == NULL)
            continue;
        
        // Keep track of children sequence
        if (last_child == NULL)
            parent->first_child = child;
        else
            last_child->next_sibling = child;
        last_child = child;
        td_tree->files++;
        td_tree->total_size += child->size;
        st_push_target(td_tree, child);
    }

    for (int i = 0; i < n_symlinks; i++) {
        st_node_t *child = st_create_node(td_tree, 'l', depth, child_index++, parent);
        if (child == NULL)
            continue;
        if (last_child == NULL)
            parent->first_child = child;
        else
            last_child->next_sibling = child;
        last_child = child;
        child->symlink = dst_sample_symlink_target(td_tree);
        if (child->symlink == NULL)
            child->symlink = parent;
        td_tree->symlinks++;
    }

    int count = 0;
    for (st_node_t *p = parent->first_child; p != NULL; p = p->next_sibling)
        count++;
    parent->size = count;
}
