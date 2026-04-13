#ifndef MFSG_DST_H
#define MFSG_DST_H

#include <stdlib.h>
#include <time.h>

#define MFSG_DIST_FILE "dist.dat"
#define DST_MAX_SECTIONS 64
#define DST_MAX_ENTRIES 32
#define DST_MAX_KEY_LEN 64
#define DST_MAX_MODE_LEN 32

struct st_tree;
struct st_node;

/* Distribution state: loaded from dist.dat; one section per [category.mode] */
enum dst_section_type { DST_SECTION_DEGREE, DST_SECTION_DISCRETE, DST_SECTION_SIZE };

struct dst_section {
    char category[DST_MAX_MODE_LEN];
    char mode[DST_MAX_MODE_LEN];
    enum dst_section_type type;
    int n;
    union {
        double degree_probs[DST_MAX_ENTRIES];
        struct { char key[DST_MAX_ENTRIES][DST_MAX_KEY_LEN]; double prob[DST_MAX_ENTRIES]; } discrete;
        struct { char label[DST_MAX_ENTRIES][DST_MAX_KEY_LEN]; int low[DST_MAX_ENTRIES], high[DST_MAX_ENTRIES]; double prob[DST_MAX_ENTRIES]; } size;
    } u;
};

typedef struct dst_state {
    struct dst_section sections[DST_MAX_SECTIONS];
    int num_sections;
    char degree_mode[DST_MAX_MODE_LEN];
    char type_mode[DST_MAX_MODE_LEN];
    char size_mode[DST_MAX_MODE_LEN];
    char perm_mode[DST_MAX_MODE_LEN];
    char filetypes_mode[DST_MAX_MODE_LEN];
    char last_error[256];
} dst_state_t;

/* dst: distribution (load from dist.dat; sampling during static tree build only) */
dst_state_t *dst_load(const char *path);
void dst_free(dst_state_t *state);
void dst_set_modes(dst_state_t *state, const char *degree_mode, const char *type_mode, const char *size_mode, const char *perm_mode, const char *filetypes_mode);
const char *dst_get_error(dst_state_t *state);

int dst_sample_degree(struct st_tree *td_tree);
int dst_sample_size(struct st_tree *td_tree);
int dst_sample_uid(struct st_tree *td_tree);
int dst_sample_gid(struct st_tree *td_tree);
int dst_sample_permissions(struct st_tree *td_tree);
void dst_sample_time(struct st_tree *td_tree, time_t *atime, time_t *mtime);
char dst_sample_type(struct st_tree *td_tree);
const char *dst_sample_extension(struct st_tree *td_tree);
struct st_node *dst_sample_symlink_target(struct st_tree *td_tree);

#endif /* MFSG_DST_H */
