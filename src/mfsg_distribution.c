#include "mfsg_distribution.h"
#include "mfsg_static_tree.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Distribution loader: parse dist.dat to handle custom probability distributions   */

static double dst_rand(void)
{
    return rand() / ((double)RAND_MAX + 1.0);
}

/**
 * Find section by category and mode; returns NULL if not found
 */
static struct dst_section *dst_find_section(dst_state_t *state, const char *category, const char *mode)
{
    if (state == NULL || category == NULL || mode == NULL)
        return NULL;
    for (int i = 0; i < state->num_sections; i++) {
        if (strcmp(state->sections[i].category, category) == 0 &&
            strcmp(state->sections[i].mode, mode) == 0)
            return &state->sections[i];
    }
    return NULL;
}

/**
 * Base discrete sampler: sample index from section by cumulative probability
 * Returns sampled index (0..n-1), or -1 on error or empty section
 */
static int dst_sample_discrete_index(struct dst_section *sec)
{
    if (sec == NULL || sec->n <= 0)
        return -1;
    double r = dst_rand();
    double cum = 0.0;
    for (int i = 0; i < sec->n; i++) {
        double p = (sec->type == DST_SECTION_DEGREE) ? sec->u.degree_probs[i] : sec->u.discrete.prob[i];
        cum += p;
        if (r <= cum)
            return i;
    }
    return 0;
}

/**
 * Load distribution file (dist.dat): sections [category.mode], then data lines
 * Returns state on success, NULL on error; use dst_get_error() for message
 */
dst_state_t *dst_load(const char *path)
{
    if (path == NULL) {
        return NULL;
    }
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return NULL;
    }
    dst_state_t *state = (dst_state_t *)calloc(1, sizeof(dst_state_t));
    if (state == NULL) {
        fclose(f);
        return NULL;
    }
    strncpy(state->degree_mode, "default", DST_MAX_MODE_LEN - 1);
    strncpy(state->type_mode, "default", DST_MAX_MODE_LEN - 1);
    strncpy(state->size_mode, "default", DST_MAX_MODE_LEN - 1);
    strncpy(state->perm_mode, "default", DST_MAX_MODE_LEN - 1);
    strncpy(state->filetypes_mode, "default", DST_MAX_MODE_LEN - 1);

    char line[4096];
    char pushback[4096];
    int has_pushback = 0;
    while (state->num_sections < DST_MAX_SECTIONS) {
        if (has_pushback) {
            strncpy(line, pushback, sizeof(line) - 1);
            line[sizeof(line) - 1] = '\0';
            has_pushback = 0;
        } else {
            if (fgets(line, sizeof(line), f) == NULL)
                break;
        }
        char *p = line;
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '#' || *p == '\n' || *p == '\0')
            continue;
        if (*p == '[') {
            char category[DST_MAX_MODE_LEN];
            char mode[DST_MAX_MODE_LEN];
            if (sscanf(p, "[%31[^.].%31[^]]]", category, mode) != 2)
                continue;
            struct dst_section *sec = &state->sections[state->num_sections];
            memset(sec, 0, sizeof(*sec));
            strncpy(sec->category, category, DST_MAX_MODE_LEN - 1);
            strncpy(sec->mode, mode, DST_MAX_MODE_LEN - 1);

            if (strcmp(category, "degree") == 0) {
                sec->type = DST_SECTION_DEGREE;
                sec->n = 0;
                while (sec->n < DST_MAX_ENTRIES && fgets(line, sizeof(line), f) != NULL) {
                    p = line;
                    while (*p == ' ' || *p == '\t')
                        p++;
                    if (*p == '#' || *p == '\n' || *p == '\0')
                        continue;
                    if (*p == '[')
                        break;
                    while (*p && sec->n < DST_MAX_ENTRIES) {
                        while (*p == ' ' || *p == '\t')
                            p++;
                        if (!*p || *p == '\n')
                            break;
                        char *end;
                        double v = strtod(p, &end);
                        if (end == p)
                            break;
                        sec->u.degree_probs[sec->n++] = v;
                        p = end;
                    }
                    break;
                }
            } else if (strcmp(category, "type") == 0 || strcmp(category, "filetypes") == 0 || strcmp(category, "permissions") == 0) {
                sec->type = DST_SECTION_DISCRETE;
                sec->n = 0;
                while (sec->n < DST_MAX_ENTRIES && fgets(line, sizeof(line), f) != NULL) {
                    p = line;
                    while (*p == ' ' || *p == '\t')
                        p++;
                    if (*p == '#' || *p == '\n' || *p == '\0')
                        continue;
                    if (*p == '[') {
                        strncpy(pushback, line, sizeof(pushback) - 1);
                        pushback[sizeof(pushback) - 1] = '\0';
                        has_pushback = 1;
                        break;
                    }
                    char key[DST_MAX_KEY_LEN];
                    double prob;
                    if (sscanf(p, "%63s %lf", key, &prob) != 2)
                        continue;
                    strncpy(sec->u.discrete.key[sec->n], key, DST_MAX_KEY_LEN - 1);
                    sec->u.discrete.prob[sec->n] = prob;
                    sec->n++;
                }
            } else if (strcmp(category, "size") == 0) {
                sec->type = DST_SECTION_SIZE;
                sec->n = 0;
                while (sec->n < DST_MAX_ENTRIES && fgets(line, sizeof(line), f) != NULL) {
                    p = line;
                    while (*p == ' ' || *p == '\t')
                        p++;
                    if (*p == '#' || *p == '\n' || *p == '\0')
                        continue;
                    if (*p == '[') {
                        strncpy(pushback, line, sizeof(pushback) - 1);
                        pushback[sizeof(pushback) - 1] = '\0';
                        has_pushback = 1;
                        break;
                    }
                    char label[DST_MAX_KEY_LEN];
                    int low, high;
                    double prob;
                    if (sscanf(p, "%63s %d %d %lf", label, &low, &high, &prob) != 4)
                        continue;
                    strncpy(sec->u.size.label[sec->n], label, DST_MAX_KEY_LEN - 1);
                    sec->u.size.low[sec->n] = low;
                    sec->u.size.high[sec->n] = high;
                    sec->u.size.prob[sec->n] = prob;
                    sec->n++;
                }
            } else {
                continue;
            }
            if (sec->n > 0)
                state->num_sections++;
        }
    }
    fclose(f);
    if (state->num_sections == 0) {
        snprintf(state->last_error, sizeof(state->last_error), "No valid sections in %s", path);
        dst_free(state);
        return NULL;
    }
    return state;
}

/**
 * Free distribution state
 */
void dst_free(dst_state_t *state)
{
    free(state);
}

/**
 * Set current mode per category; NULL means leave unchanged
 */
void dst_set_modes(dst_state_t *state, const char *degree_mode, const char *type_mode, const char *size_mode, const char *perm_mode, const char *filetypes_mode)
{
    if (state == NULL)
        return;
    if (degree_mode != NULL)
        strncpy(state->degree_mode, degree_mode, DST_MAX_MODE_LEN - 1);
    if (type_mode != NULL)
        strncpy(state->type_mode, type_mode, DST_MAX_MODE_LEN - 1);
    if (size_mode != NULL)
        strncpy(state->size_mode, size_mode, DST_MAX_MODE_LEN - 1);
    if (perm_mode != NULL)
        strncpy(state->perm_mode, perm_mode, DST_MAX_MODE_LEN - 1);
    if (filetypes_mode != NULL)
        strncpy(state->filetypes_mode, filetypes_mode, DST_MAX_MODE_LEN - 1);
}

/**
 * Return last error message (e.g. from dst_load)
 */
const char *dst_get_error(dst_state_t *state)
{
    if (state == NULL)
        return "";
    return state->last_error;
}

/**
 * Sample number of children from degree distribution for current degree_mode
 */
int dst_sample_degree(st_tree_t *td_tree)
{
    if (td_tree == NULL || td_tree->dstate == NULL) {
        return 0;
    }
    struct dst_section *sec = dst_find_section(td_tree->dstate, "degree", td_tree->dstate->degree_mode);
    if (sec == NULL || sec->type != DST_SECTION_DEGREE || sec->n <= 0)
        return 0;
    int idx = dst_sample_discrete_index(sec);
    if (idx < 0)
        return 0;
    return idx;
}

/**
 * Sample file size from size distribution: pick category by prob, then uniform in [low, high]
 */
int dst_sample_size(st_tree_t *td_tree)
{
    if (td_tree == NULL || td_tree->dstate == NULL) {
        return 0;
    }
    struct dst_section *sec = dst_find_section(td_tree->dstate, "size", td_tree->dstate->size_mode);
    if (sec == NULL || sec->type != DST_SECTION_SIZE || sec->n <= 0)
        return 0;
    double r = dst_rand();
    double cum = 0.0;
    int low = 0, high = 0;
    for (int i = 0; i < sec->n; i++) {
        cum += sec->u.size.prob[i];
        if (r <= cum) {
            low = sec->u.size.low[i];
            high = sec->u.size.high[i];
            break;
        }
    }
    if (high <= low)
        return low;
    return low + (rand() % (high - low + 1));
}

/**
 * Sample uid from tree's user list
 */
int dst_sample_uid(st_tree_t *td_tree)
{
    if (td_tree == NULL || td_tree->num_users <= 0)
        return 0;
    return td_tree->uids[rand() % td_tree->num_users];
}

/**
 * Sample gid from tree's user-group map (primary gid per user)
 */
int dst_sample_gid(st_tree_t *td_tree)
{
    if (td_tree == NULL || td_tree->num_users <= 0)
        return 0;
    return td_tree->user_group_map[rand() % td_tree->num_users].gid;
}

/**
 * Sample file mode from permissions distribution; key is octal string (e.g. 0o644)
 */
int dst_sample_permissions(st_tree_t *td_tree)
{
    if (td_tree == NULL || td_tree->dstate == NULL) {
        return 0644;
    }
    struct dst_section *sec = dst_find_section(td_tree->dstate, "permissions", td_tree->dstate->perm_mode);
    if (sec == NULL || sec->type != DST_SECTION_DISCRETE || sec->n <= 0)
        return 0644;
    int idx = dst_sample_discrete_index(sec);
    if (idx < 0)
        return 0644;
    const char *key = sec->u.discrete.key[idx];
    if (strncmp(key, "0o", 2) == 0)
        return (int)strtol(key + 2, NULL, 8);
    return (int)strtol(key, NULL, 8);
}

/**
 * Sample atime and mtime within tree's time range (mtime then atime after)
 */
void dst_sample_time(st_tree_t *td_tree, time_t *atime, time_t *mtime)
{
    if (td_tree == NULL || atime == NULL || mtime == NULL)
        return;
    time_t start = td_tree->time_start;
    time_t end = td_tree->time_end;
    if (end <= start)
        end = start + 1;
    time_t crtime = start + (rand() % (int)(end - start + 1));
    time_t ctime = crtime + (rand() % 1001);
    *mtime = ctime + (rand() % 1001);
    *atime = *mtime + (rand() % 1001);
}

/**
 * Sample node type from type distribution: file->'f', folder->'d', symlink->'l'
 */
char dst_sample_type(st_tree_t *td_tree)
{
    if (td_tree == NULL || td_tree->dstate == NULL) {
        return 'f';
    }
    struct dst_section *sec = dst_find_section(td_tree->dstate, "type", td_tree->dstate->type_mode);
    if (sec == NULL || sec->type != DST_SECTION_DISCRETE || sec->n <= 0)
        return 'f';
    int idx = dst_sample_discrete_index(sec);
    if (idx < 0)
        return 'f';
    const char *key = sec->u.discrete.key[idx];
    if (strcmp(key, "file") == 0)
        return 'f';
    if (strcmp(key, "folder") == 0)
        return 'd';
    if (strcmp(key, "symlink") == 0)
        return 'l';
    return 'f';
}

/**
 * Sample file extension from filetypes distribution; pointer valid until dst_free
 */
const char *dst_sample_extension(st_tree_t *td_tree)
{
    if (td_tree == NULL || td_tree->dstate == NULL) {
        return ".txt";
    }
    struct dst_section *sec = dst_find_section(td_tree->dstate, "filetypes", td_tree->dstate->filetypes_mode);
    if (sec == NULL || sec->type != DST_SECTION_DISCRETE || sec->n <= 0)
        return ".txt";
    int idx = dst_sample_discrete_index(sec);
    if (idx < 0)
        return ".txt";
    return sec->u.discrete.key[idx];
}

/**
 * Sample a symlink target from tree's target list (files/dirs only)
 */
st_node_t *dst_sample_symlink_target(st_tree_t *td_tree)
{
    if (td_tree == NULL || td_tree->num_targets <= 0)
        return NULL;
    return td_tree->target_list[rand() % td_tree->num_targets];
}
