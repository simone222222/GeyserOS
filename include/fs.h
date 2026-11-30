#ifndef GEYSEROS_FS_H
#define GEYSEROS_FS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FS_MAX_NODES     128
#define FS_MAX_NAME      48
#define FS_MAX_PATH      192
#define FS_ROOT_IDX      0

typedef enum fs_node_type {
    FS_NODE_UNUSED = 0,
    FS_NODE_DIR    = 1,
    FS_NODE_FILE   = 2
} fs_node_type_t;

typedef struct fs_node {
    fs_node_type_t type;
    int            parent;
    char           name[FS_MAX_NAME];
    uint8_t       *data;
    uint32_t       size;
    uint32_t       capacity;
    uint32_t       modified_tick;
    bool           readonly;
} fs_node_t;

void             fs_init(void);
int              fs_resolve(const char *path);
int              fs_resolve_from(int cwd_idx, const char *path);
bool             fs_build_path(int node_idx, char *buf, size_t buf_size);
const fs_node_t *fs_get_node(int node_idx);
int              fs_list_dir(int dir_idx, int *out_indices, int max_items);

int              fs_mkdir(const char *path);
int              fs_touch(const char *path);
bool             fs_write_file(const char *path, const void *data, uint32_t size);
bool             fs_append_file(const char *path, const void *data, uint32_t size);
int              fs_read_file(const char *path, void *buf, uint32_t max_size);
bool             fs_remove(const char *path);
bool             fs_copy(const char *src_path, const char *dst_path);
bool             fs_rename(const char *src_path, const char *dst_path);

uint32_t         fs_used_nodes(void);
uint32_t         fs_total_bytes(void);
uint32_t         fs_check_integrity(void);

#endif /* GEYSEROS_FS_H */
