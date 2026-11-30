#include <fs.h>
#include <memory.h>
#include <string.h>
#include <timer.h>
#include <vbe.h>
#include <log.h>

static fs_node_t g_nodes[FS_MAX_NODES];

static int fs_alloc_node(void) {
    for (int i = 1; i < FS_MAX_NODES; i++) {
        if (g_nodes[i].type == FS_NODE_UNUSED) {
            memset(&g_nodes[i], 0, sizeof(fs_node_t));
            return i;
        }
    }
    return -1;
}

static int fs_find_child(int dir_idx, const char *name) {
    if (dir_idx < 0 || dir_idx >= FS_MAX_NODES || g_nodes[dir_idx].type != FS_NODE_DIR) {
        return -1;
    }
    for (int i = 1; i < FS_MAX_NODES; i++) {
        if (g_nodes[i].type != FS_NODE_UNUSED &&
            g_nodes[i].parent == dir_idx &&
            strcmp(g_nodes[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

int fs_resolve_from(int cwd_idx, const char *path) {
    if (!path || !*path) return cwd_idx;

    int cur = (path[0] == '/') ? FS_ROOT_IDX : cwd_idx;
    if (cur < 0 || cur >= FS_MAX_NODES || g_nodes[cur].type != FS_NODE_DIR) {
        cur = FS_ROOT_IDX;
    }

    const char *p = path;
    char comp[FS_MAX_NAME];

    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;

        size_t len = 0;
        while (*p && *p != '/' && len + 1 < FS_MAX_NAME) {
            comp[len++] = *p++;
        }
        comp[len] = '\0';
        while (*p && *p != '/') p++;

        if (strcmp(comp, ".") == 0) {
            continue;
        }
        if (strcmp(comp, "..") == 0) {
            if (cur != FS_ROOT_IDX) {
                cur = g_nodes[cur].parent;
            }
            continue;
        }

        int next = fs_find_child(cur, comp);
        if (next < 0) return -1;
        cur = next;
    }

    return cur;
}

int fs_resolve(const char *path) {
    return fs_resolve_from(FS_ROOT_IDX, path);
}

static bool fs_split_parent(const char *path, int *out_parent, char *out_leaf) {
    if (!path || !*path) return false;

    char clean[FS_MAX_PATH];
    strncpy(clean, path, sizeof(clean) - 1);
    clean[sizeof(clean) - 1] = '\0';

    /* Strip trailing slashes unless root */
    size_t len = strlen(clean);
    while (len > 1 && clean[len - 1] == '/') {
        clean[--len] = '\0';
    }

    char *slash = strrchr(clean, '/');
    if (!slash) {
        *out_parent = FS_ROOT_IDX;
        strncpy(out_leaf, clean, FS_MAX_NAME - 1);
        out_leaf[FS_MAX_NAME - 1] = '\0';
        return out_leaf[0] != '\0';
    }

    if (slash == clean) {
        *out_parent = FS_ROOT_IDX;
    } else {
        *slash = '\0';
        *out_parent = fs_resolve(clean);
    }

    strncpy(out_leaf, slash + 1, FS_MAX_NAME - 1);
    out_leaf[FS_MAX_NAME - 1] = '\0';
    return (*out_parent >= 0 && g_nodes[*out_parent].type == FS_NODE_DIR && out_leaf[0] != '\0');
}

bool fs_build_path(int node_idx, char *buf, size_t buf_size) {
    if (!buf || buf_size < 2 || node_idx < 0 || node_idx >= FS_MAX_NODES ||
        g_nodes[node_idx].type == FS_NODE_UNUSED) {
        return false;
    }
    if (node_idx == FS_ROOT_IDX) {
        strcpy(buf, "/");
        return true;
    }

    int chain[16];
    int depth = 0;
    int cur = node_idx;
    while (cur != FS_ROOT_IDX && depth < 16) {
        chain[depth++] = cur;
        cur = g_nodes[cur].parent;
    }

    buf[0] = '\0';
    for (int i = depth - 1; i >= 0; i--) {
        strncat(buf, "/", buf_size - strlen(buf) - 1);
        strncat(buf, g_nodes[chain[i]].name, buf_size - strlen(buf) - 1);
    }
    return true;
}

const fs_node_t *fs_get_node(int node_idx) {
    if (node_idx < 0 || node_idx >= FS_MAX_NODES || g_nodes[node_idx].type == FS_NODE_UNUSED) {
        return NULL;
    }
    return &g_nodes[node_idx];
}

int fs_list_dir(int dir_idx, int *out_indices, int max_items) {
    if (dir_idx < 0 || dir_idx >= FS_MAX_NODES || g_nodes[dir_idx].type != FS_NODE_DIR) {
        return 0;
    }
    int count = 0;
    /* List directories first, then files */
    for (int pass = 0; pass < 2; pass++) {
        fs_node_type_t want = (pass == 0) ? FS_NODE_DIR : FS_NODE_FILE;
        for (int i = 1; i < FS_MAX_NODES && count < max_items; i++) {
            if (g_nodes[i].type == want && g_nodes[i].parent == dir_idx) {
                if (out_indices) out_indices[count] = i;
                count++;
            }
        }
    }
    return count;
}

int fs_mkdir(const char *path) {
    int existing = fs_resolve(path);
    if (existing >= 0) {
        return (g_nodes[existing].type == FS_NODE_DIR) ? existing : -1;
    }
    int parent;
    char leaf[FS_MAX_NAME];
    if (!fs_split_parent(path, &parent, leaf)) return -1;

    int idx = fs_alloc_node();
    if (idx < 0) return -1;

    g_nodes[idx].type          = FS_NODE_DIR;
    g_nodes[idx].parent        = parent;
    g_nodes[idx].modified_tick = timer_get_ticks();
    strcpy(g_nodes[idx].name, leaf);
    return idx;
}

int fs_touch(const char *path) {
    int existing = fs_resolve(path);
    if (existing >= 0) {
        if (g_nodes[existing].type == FS_NODE_FILE) {
            g_nodes[existing].modified_tick = timer_get_ticks();
            return existing;
        }
        return -1;
    }
    int parent;
    char leaf[FS_MAX_NAME];
    if (!fs_split_parent(path, &parent, leaf)) return -1;

    int idx = fs_alloc_node();
    if (idx < 0) return -1;

    g_nodes[idx].type          = FS_NODE_FILE;
    g_nodes[idx].parent        = parent;
    g_nodes[idx].modified_tick = timer_get_ticks();
    strcpy(g_nodes[idx].name, leaf);
    return idx;
}

bool fs_write_file(const char *path, const void *data, uint32_t size) {
    int idx = fs_touch(path);
    if (idx < 0 || g_nodes[idx].readonly) return false;

    fs_node_t *n = &g_nodes[idx];
    uint32_t need = size + 1U;
    if (need > n->capacity) {
        uint32_t cap = (need < 128U) ? 128U : ((need + 255U) & ~255U);
        uint8_t *nbuf = (uint8_t *)kmalloc(cap);
        if (!nbuf) return false;
        if (n->data) kfree(n->data);
        n->data     = nbuf;
        n->capacity = cap;
    }

    if (size > 0 && data) {
        memcpy(n->data, data, size);
    }
    if (n->data) {
        n->data[size] = '\0';
    }
    n->size          = size;
    n->modified_tick = timer_get_ticks();
    return true;
}

bool fs_append_file(const char *path, const void *data, uint32_t size) {
    int idx = fs_touch(path);
    if (idx < 0 || g_nodes[idx].readonly) return false;
    if (size == 0 || !data) return true;

    fs_node_t *n = &g_nodes[idx];
    uint32_t new_size = n->size + size;
    uint32_t need     = new_size + 1U;
    if (need > n->capacity) {
        uint32_t cap = (need + 255U) & ~255U;
        uint8_t *nbuf = (uint8_t *)kmalloc(cap);
        if (!nbuf) return false;
        if (n->data && n->size > 0) {
            memcpy(nbuf, n->data, n->size);
        }
        if (n->data) kfree(n->data);
        n->data     = nbuf;
        n->capacity = cap;
    }

    memcpy(n->data + n->size, data, size);
    n->data[new_size] = '\0';
    n->size           = new_size;
    n->modified_tick  = timer_get_ticks();
    return true;
}

int fs_read_file(const char *path, void *buf, uint32_t max_size) {
    int idx = fs_resolve(path);
    if (idx < 0 || g_nodes[idx].type != FS_NODE_FILE) return -1;

    fs_node_t *n = &g_nodes[idx];
    uint32_t to_copy = (n->size < max_size) ? n->size : max_size;
    if (to_copy > 0 && buf && n->data) {
        memcpy(buf, n->data, to_copy);
    }
    return (int)to_copy;
}

static void fs_remove_recursive(int idx) {
    if (idx <= FS_ROOT_IDX || idx >= FS_MAX_NODES) return;
    if (g_nodes[idx].type == FS_NODE_DIR) {
        for (int i = 1; i < FS_MAX_NODES; i++) {
            if (g_nodes[i].type != FS_NODE_UNUSED && g_nodes[i].parent == idx) {
                fs_remove_recursive(i);
            }
        }
    }
    if (g_nodes[idx].data) {
        kfree(g_nodes[idx].data);
        g_nodes[idx].data = NULL;
    }
    memset(&g_nodes[idx], 0, sizeof(fs_node_t));
}

bool fs_remove(const char *path) {
    int idx = fs_resolve(path);
    if (idx <= FS_ROOT_IDX || g_nodes[idx].readonly) return false;
    fs_remove_recursive(idx);
    return true;
}

bool fs_copy(const char *src_path, const char *dst_path) {
    int sidx = fs_resolve(src_path);
    if (sidx < 0 || g_nodes[sidx].type != FS_NODE_FILE) return false;
    return fs_write_file(dst_path, g_nodes[sidx].data, g_nodes[sidx].size);
}

bool fs_rename(const char *src_path, const char *dst_path) {
    int sidx = fs_resolve(src_path);
    if (sidx <= FS_ROOT_IDX || g_nodes[sidx].readonly) return false;
    if (fs_resolve(dst_path) >= 0) return false;

    int new_parent;
    char new_leaf[FS_MAX_NAME];
    if (!fs_split_parent(dst_path, &new_parent, new_leaf)) return false;

    g_nodes[sidx].parent = new_parent;
    strcpy(g_nodes[sidx].name, new_leaf);
    g_nodes[sidx].modified_tick = timer_get_ticks();
    return true;
}

uint32_t fs_used_nodes(void) {
    uint32_t n = 0;
    for (int i = 0; i < FS_MAX_NODES; i++) {
        if (g_nodes[i].type != FS_NODE_UNUSED) n++;
    }
    return n;
}

uint32_t fs_total_bytes(void) {
    uint32_t total = 0;
    for (int i = 0; i < FS_MAX_NODES; i++) {
        if (g_nodes[i].type == FS_NODE_FILE) total += g_nodes[i].size;
    }
    return total;
}

uint32_t fs_check_integrity(void) {
    uint32_t errors = 0;
    if (g_nodes[FS_ROOT_IDX].type != FS_NODE_DIR) errors++;
    for (int i = 1; i < FS_MAX_NODES; i++) {
        if (g_nodes[i].type == FS_NODE_UNUSED) continue;
        int p = g_nodes[i].parent;
        if (p < 0 || p >= FS_MAX_NODES || g_nodes[p].type != FS_NODE_DIR) {
            errors++;
        }
        if (g_nodes[i].type == FS_NODE_FILE && g_nodes[i].size > 0 && !g_nodes[i].data) {
            errors++;
        }
    }
    return errors;
}

/* Generate a sample RLE32 GIMG artwork ("Geyser Fountain") for Paint & File Explorer */
static void fs_seed_sample_gimg(void) {
    const uint16_t W = 420;
    const uint16_t H = 260;
    uint32_t *canvas = (uint32_t *)kmalloc((size_t)W * H * sizeof(uint32_t));
    if (!canvas) return;

    /* Sky gradient + geothermal horizon + erupting cyan geyser */
    for (int y = 0; y < H; y++) {
        uint32_t sky = (y < 185)
            ? RGB(14 + y / 4, 28 + y / 3, 58 + y / 2)
            : RGB(38, 48, 60);
        for (int x = 0; x < W; x++) {
            canvas[y * W + x] = sky;
        }
    }
    /* Sun / moon glow */
    for (int y = 20; y < 80; y++) {
        for (int x = 310; x < 370; x++) {
            int dx = x - 340, dy = y - 50;
            if (dx * dx + dy * dy <= 24 * 24) {
                canvas[y * W + x] = RGB(255, 220, 120);
            }
        }
    }
    /* Volcanic basin rim */
    for (int y = 175; y < 205; y++) {
        int half = 45 + (y - 175) * 3;
        for (int x = W / 2 - half; x <= W / 2 + half; x++) {
            if (x >= 0 && x < W) canvas[y * W + x] = RGB(76, 88, 104);
        }
    }
    /* Geyser water plume */
    for (int y = 45; y < 185; y++) {
        int spread = 6 + (185 - y) / 7;
        for (int x = W / 2 - spread; x <= W / 2 + spread; x++) {
            int dist = (x > W / 2) ? (x - W / 2) : (W / 2 - x);
            if (dist <= spread / 2) {
                canvas[y * W + x] = RGB(220, 250, 255);
            } else {
                canvas[y * W + x] = RGB(56, 198, 244);
            }
        }
    }

    /* RLE32 encode: "GIMG" (4B) + uint16 W + uint16 H + (uint16 count, uint32 rgb)... */
    size_t max_bytes = 8U + (size_t)W * H * 6U;
    uint8_t *rle = (uint8_t *)kmalloc(max_bytes);
    if (rle) {
        rle[0] = 'G'; rle[1] = 'I'; rle[2] = 'M'; rle[3] = 'G';
        *(uint16_t *)(rle + 4) = W;
        *(uint16_t *)(rle + 6) = H;
        size_t pos = 8;

        uint32_t total = (uint32_t)W * H;
        uint32_t i = 0;
        while (i < total) {
            uint32_t col = canvas[i];
            uint16_t run = 1;
            while (i + run < total && canvas[i + run] == col && run < 65535U) {
                run++;
            }
            *(uint16_t *)(rle + pos) = run;
            *(uint32_t *)(rle + pos + 2) = col;
            pos += 6;
            i += run;
        }
        fs_write_file("/pictures/geyser.gimg", rle, (uint32_t)pos);
        kfree(rle);
    }
    kfree(canvas);
}

void fs_init(void) {
    memset(g_nodes, 0, sizeof(g_nodes));

    g_nodes[FS_ROOT_IDX].type     = FS_NODE_DIR;
    g_nodes[FS_ROOT_IDX].parent   = FS_ROOT_IDX;
    g_nodes[FS_ROOT_IDX].readonly = true;
    strcpy(g_nodes[FS_ROOT_IDX].name, "/");

    fs_mkdir("/bin");
    fs_mkdir("/docs");
    fs_mkdir("/pictures");
    fs_mkdir("/etc");
    fs_mkdir("/logs");

    const char *welcome =
        "Welcome to GeyserOS v1.0!\n"
        "=========================\n\n"
        "GeyserOS is a 32-bit x86 operating system written in C featuring:\n"
        "  * VBE Linear Framebuffer Graphics + Double-Buffered Compositor\n"
        "  * Animated Startup Sequence & Hardware Diagnostics\n"
        "  * Interactive Windowed Desktop & Start Menu\n"
        "  * Built-in Apps: Notepad, Paint, File Explorer, Settings, Log\n"
        "  * Custom Shell: gysh (available on Desktop & Emergency Mode)\n"
        "  * Emergency Recovery Mode (F8 at boot, Start Menu, or Ctrl+Alt+E)\n\n"
        "Quick Keyboard Shortcuts:\n"
        "  * Super / Alt+S    : Toggle Start Menu\n"
        "  * Ctrl+Alt+T       : Launch gysh Terminal\n"
        "  * Ctrl+Alt+E / F12 : Enter Emergency Mode\n"
        "  * Ctrl+S (Notepad) : Save current file to GeyserFS\n";
    fs_write_file("/docs/welcome.txt", welcome, (uint32_t)strlen(welcome));

    const char *readme =
        "GeyserOS System Architecture\n"
        "----------------------------\n"
        "Kernel Base  : 0x00100000 (1 MiB Protected Mode ELF32)\n"
        "RAM Profile  : 65 MB Target Profile (Dynamic Heap Allocator)\n"
        "Display      : VESA VBE 2.0/3.0 + Bochs/QEMU BGA Runtime Mode Switch\n"
        "Interrupts   : 256-entry IDT, 8259 PIC Remapped (0x20..0x2F), PIT 1000Hz\n"
        "Filesystem   : GeyserFS Hierarchical RAM VFS\n"
        "Shell        : gysh (Geyser Shell v1.0)\n";
    fs_write_file("/docs/readme.txt", readme, (uint32_t)strlen(readme));

    const char *notes =
        "My GeyserOS Scratchpad\n"
        "----------------------\n"
        "- Try editing this file in Notepad and clicking [Save]!\n"
        "- Open Paint to draw pixel art and save .gimg files to /pictures.\n"
        "- Open gysh and run 'gyfetch', 'lspci', 'dmesg', or 'ls /docs'.\n";
    fs_write_file("/docs/notes.txt", notes, (uint32_t)strlen(notes));

    const char *conf =
        "# GeyserOS Configuration (/etc/geyser.conf)\n"
        "OS_NAME=GeyserOS\n"
        "OS_VERSION=1.0.0\n"
        "MEMORY_PROFILE_MB=65\n"
        "DEFAULT_SHELL=/bin/gysh\n"
        "VBE_DEFAULT_MODE=1024x768x32\n"
        "SERIAL_LOG=COM1:38400\n";
    fs_write_file("/etc/geyser.conf", conf, (uint32_t)strlen(conf));

    const char *gysh_bin = "#!/bin/gysh\n# GeyserOS Built-in Interactive Command Shell\n";
    fs_write_file("/bin/gysh", gysh_bin, (uint32_t)strlen(gysh_bin));

    fs_seed_sample_gimg();

    KLOG_OK("FS", "GeyserFS mounted (%u nodes, %u bytes initial payload)",
            fs_used_nodes(), fs_total_bytes());
}
