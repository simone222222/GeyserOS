#include <apps.h>
#include <vbe.h>
#include <fs.h>
#include <memory.h>
#include <string.h>
#include <log.h>

typedef struct explorer_state {
    int  cwd_idx;
    int  selected_node;
    int  scroll_off;
    int  prompt_mode; /* 0=none, 1=new file, 2=new folder */
    char input_name[FS_MAX_NAME];
    char status[80];
} explorer_state_t;

static const char *const g_quick_dirs[] = {
    "/", "/docs", "/pictures", "/etc", "/logs", "/bin"
};

static bool ends_with_ci(const char *str, const char *suffix) {
    size_t sl = strlen(str);
    size_t fl = strlen(suffix);
    if (fl > sl) return false;
    return strcasecmp(str + sl - fl, suffix) == 0;
}

static void explorer_activate_node(explorer_state_t *st, int node_idx) {
    const fs_node_t *n = fs_get_node(node_idx);
    if (!n) return;

    if (n->type == FS_NODE_DIR) {
        st->cwd_idx       = node_idx;
        st->selected_node = -1;
        st->scroll_off    = 0;
        snprintf(st->status, sizeof(st->status), "Opened folder '%s'", n->name);
        return;
    }

    char full[FS_MAX_PATH];
    if (!fs_build_path(node_idx, full, sizeof(full))) return;

    if (ends_with_ci(n->name, ".gimg")) {
        app_paint_open(full);
        snprintf(st->status, sizeof(st->status), "Opened %s in Paint", n->name);
    } else {
        app_notepad_open(full);
        snprintf(st->status, sizeof(st->status), "Opened %s in Notepad", n->name);
    }
}

static void explorer_commit_create(explorer_state_t *st) {
    if (!st->input_name[0]) {
        st->prompt_mode = 0;
        return;
    }
    char dirpath[FS_MAX_PATH];
    fs_build_path(st->cwd_idx, dirpath, sizeof(dirpath));

    char full[FS_MAX_PATH];
    if (strcmp(dirpath, "/") == 0) {
        snprintf(full, sizeof(full), "/%s", st->input_name);
    } else {
        snprintf(full, sizeof(full), "%s/%s", dirpath, st->input_name);
    }

    if (st->prompt_mode == 1) {
        const char *seed = "";
        if (fs_write_file(full, seed, 0)) {
            snprintf(st->status, sizeof(st->status), "Created file %s", full);
            KLOG_INFO("EXPLORER", "Created file %s", full);
        }
    } else if (st->prompt_mode == 2) {
        if (fs_mkdir(full) >= 0) {
            snprintf(st->status, sizeof(st->status), "Created folder %s", full);
            KLOG_INFO("EXPLORER", "Created folder %s", full);
        }
    }
    st->prompt_mode   = 0;
    st->input_name[0] = '\0';
}

static void explorer_draw(wm_window_t *win, int cx, int cy, int cw, int ch) {
    explorer_state_t *st = (explorer_state_t *)win->app_data;
    if (!st) return;

    if (!fs_get_node(st->cwd_idx)) st->cwd_idx = FS_ROOT_IDX;

    /* Toolbar */
    vbe_fill_rect(cx, cy, cw, 34, RGB(28, 36, 52));
    vbe_draw_hline(cx, cy + 34, cw, RGB(52, 68, 92));

    ui_button(cx + 6,   cy + 5, 44, 24, "Up",      RGB(44, 58, 82),  RGB(240,248,255), -1, -1, false);
    ui_button(cx + 54,  cy + 5, 52, 24, "Home",    RGB(44, 58, 82),  RGB(240,248,255), -1, -1, false);
    ui_button(cx + 110, cy + 5, 62, 24, "+File",   RGB(32, 118, 96), RGB(255,255,255), -1, -1, false);
    ui_button(cx + 176, cy + 5, 64, 24, "+Dir",    RGB(38, 108, 168),RGB(255,255,255), -1, -1, false);
    ui_button(cx + 244, cy + 5, 54, 24, "Open",    RGB(44, 58, 82),  RGB(240,248,255), -1, -1, false);
    ui_button(cx + 302, cy + 5, 56, 24, "Del",     RGB(132, 46, 58), RGB(255,235,235), -1, -1, false);

    /* Address / Creation Bar */
    vbe_fill_rect(cx, cy + 35, cw, 26, RGB(18, 25, 38));
    vbe_draw_hline(cx, cy + 61, cw, RGB(46, 60, 82));

    if (st->prompt_mode != 0) {
        char ptxt[96];
        snprintf(ptxt, sizeof(ptxt), "%s name: %s_  (Enter=Create, Esc=Cancel)",
                 (st->prompt_mode == 1) ? "New File" : "New Folder", st->input_name);
        vbe_draw_text_clipped(cx + 10, cy + 40, cw - 20, ptxt, RGB(96, 224, 255));
    } else {
        char cur_path[FS_MAX_PATH];
        fs_build_path(st->cwd_idx, cur_path, sizeof(cur_path));
        char loc[FS_MAX_PATH + 16];
        snprintf(loc, sizeof(loc), "Location: %s", cur_path);
        vbe_draw_text_clipped(cx + 10, cy + 40, cw - 20, loc, RGB(212, 232, 252));
    }

    int body_y = cy + 62;
    int body_h = ch - 62 - 24;
    int side_w = 112;

    /* Left Quick-Access Sidebar */
    vbe_fill_rect(cx, body_y, side_w, body_h, RGB(20, 27, 40));
    vbe_draw_vline(cx + side_w, body_y, body_h, RGB(46, 60, 82));
    vbe_draw_text(cx + 10, body_y + 8, "PLACES", RGB(120, 152, 188));

    char cwd_str[FS_MAX_PATH];
    fs_build_path(st->cwd_idx, cwd_str, sizeof(cwd_str));
    for (int i = 0; i < 6; i++) {
        bool active = (strcmp(cwd_str, g_quick_dirs[i]) == 0);
        uint32_t bg = active ? RGB(36, 128, 184) : RGB(28, 38, 56);
        ui_button(cx + 8, body_y + 30 + i * 28, side_w - 16, 24,
                  g_quick_dirs[i], bg, RGB(235, 245, 255), -1, -1, false);
    }

    /* Main File Listing Table */
    int list_x = cx + side_w + 1;
    int list_w = cw - side_w - 1;
    vbe_fill_rect(list_x, body_y, list_w, body_h, RGB(14, 19, 28));

    vbe_fill_rect(list_x, body_y, list_w, 22, RGB(24, 32, 46));
    vbe_draw_text(list_x + 34, body_y + 3, "Name", RGB(154, 180, 210));
    vbe_draw_text(list_x + list_w - 170, body_y + 3, "Type", RGB(154, 180, 210));
    vbe_draw_text(list_x + list_w - 72,  body_y + 3, "Size", RGB(154, 180, 210));

    int items[FS_MAX_NODES];
    int count = fs_list_dir(st->cwd_idx, items, FS_MAX_NODES);
    int vis_rows = (body_h - 24) / 26;

    for (int r = 0; r < vis_rows; r++) {
        int idx_pos = st->scroll_off + r;
        if (idx_pos >= count) break;
        int nidx = items[idx_pos];
        const fs_node_t *n = fs_get_node(nidx);
        if (!n) continue;

        int ry = body_y + 24 + r * 26;
        bool sel = (nidx == st->selected_node);
        if (sel) {
            vbe_fill_rect(list_x + 2, ry, list_w - 4, 24, RGB(28, 86, 134));
            vbe_draw_rect(list_x + 2, ry, list_w - 4, 24, RGB(64, 188, 242));
        } else if ((r & 1) == 1) {
            vbe_fill_rect(list_x + 2, ry, list_w - 4, 24, RGB(17, 23, 34));
        }

        /* Item icon */
        if (n->type == FS_NODE_DIR) {
            vbe_fill_rounded_rect(list_x + 10, ry + 5, 18, 14, 2, RGB(238, 184, 54));
            vbe_fill_rect(list_x + 10, ry + 3, 9, 3, RGB(255, 212, 92));
        } else if (ends_with_ci(n->name, ".gimg")) {
            vbe_fill_rounded_rect(list_x + 10, ry + 4, 18, 16, 2, RGB(144, 86, 232));
            vbe_fill_circle(list_x + 19, ry + 12, 4, RGB(90, 235, 255));
        } else {
            vbe_fill_rounded_rect(list_x + 11, ry + 3, 16, 18, 2, RGB(215, 232, 248));
            vbe_fill_rect(list_x + 13, ry + 7, 12, 2, RGB(70, 120, 180));
            vbe_fill_rect(list_x + 13, ry + 12, 10, 2, RGB(70, 120, 180));
        }

        vbe_draw_text_clipped(list_x + 34, ry + 4, list_w - 210, n->name,
                              (n->type == FS_NODE_DIR) ? RGB(255, 224, 130) : RGB(234, 242, 252));

        const char *tstr = (n->type == FS_NODE_DIR) ? "Folder"
                         : ends_with_ci(n->name, ".gimg") ? "GIMG Art"
                         : ends_with_ci(n->name, ".log")  ? "System Log"
                         : "Text File";
        vbe_draw_text(list_x + list_w - 170, ry + 4, tstr, RGB(148, 170, 198));

        if (n->type == FS_NODE_FILE) {
            char sz[20];
            snprintf(sz, sizeof(sz), "%u B", n->size);
            vbe_draw_text(list_x + list_w - 72, ry + 4, sz, RGB(168, 196, 222));
        } else {
            vbe_draw_text(list_x + list_w - 72, ry + 4, "--", RGB(110, 130, 155));
        }
    }

    /* Status Bar */
    int sy = cy + ch - 24;
    vbe_fill_rect(cx, sy, cw, 24, RGB(24, 32, 46));
    vbe_draw_hline(cx, sy, cw, RGB(48, 64, 88));

    char sbar[120];
    snprintf(sbar, sizeof(sbar), "%d items (%u total FS bytes)  |  %s",
             count, fs_total_bytes(), st->status);
    vbe_draw_text_clipped(cx + 8, sy + 4, cw - 16, sbar, RGB(168, 194, 222));
}

static void explorer_mouse(wm_window_t *win, int lx, int ly, int cw, int ch, const mouse_state_t *ms) {
    (void)cw;
    explorer_state_t *st = (explorer_state_t *)win->app_data;
    if (!st || !ms->left_pressed) return;

    /* Toolbar buttons */
    if (ly >= 5 && ly < 29) {
        if (lx >= 6 && lx < 50) {
            const fs_node_t *cur = fs_get_node(st->cwd_idx);
            if (cur) st->cwd_idx = cur->parent;
            st->selected_node = -1;
            return;
        }
        if (lx >= 54 && lx < 106) {
            st->cwd_idx       = FS_ROOT_IDX;
            st->selected_node = -1;
            return;
        }
        if (lx >= 110 && lx < 172) {
            st->prompt_mode   = 1;
            st->input_name[0] = '\0';
            return;
        }
        if (lx >= 176 && lx < 240) {
            st->prompt_mode   = 2;
            st->input_name[0] = '\0';
            return;
        }
        if (lx >= 244 && lx < 298) {
            if (st->selected_node >= 0) explorer_activate_node(st, st->selected_node);
            return;
        }
        if (lx >= 302 && lx < 358) {
            if (st->selected_node > FS_ROOT_IDX) {
                char full[FS_MAX_PATH];
                if (fs_build_path(st->selected_node, full, sizeof(full)) && fs_remove(full)) {
                    snprintf(st->status, sizeof(st->status), "Deleted %s", full);
                    st->selected_node = -1;
                } else {
                    strcpy(st->status, "Cannot delete protected item");
                }
            }
            return;
        }
    }

    int body_y = 62;
    int body_h = ch - 62 - 24;
    int side_w = 112;

    /* Quick-access sidebar */
    if (lx >= 8 && lx < side_w - 8 && ly >= body_y + 30 && ly < body_y + 30 + 6 * 28) {
        int q = (ly - (body_y + 30)) / 28;
        if (q >= 0 && q < 6) {
            int idx = fs_resolve(g_quick_dirs[q]);
            if (idx >= 0) {
                st->cwd_idx       = idx;
                st->selected_node = -1;
                st->scroll_off    = 0;
            }
        }
        return;
    }

    /* File table rows */
    if (lx > side_w && ly >= body_y + 24 && ly < body_y + body_h) {
        int row = (ly - (body_y + 24)) / 26;
        int items[FS_MAX_NODES];
        int count = fs_list_dir(st->cwd_idx, items, FS_MAX_NODES);
        int pos = st->scroll_off + row;
        if (pos >= 0 && pos < count) {
            int clicked = items[pos];
            const fs_node_t *n = fs_get_node(clicked);
            if (n && n->type == FS_NODE_DIR) {
                /* Single-click navigates directly into folders; files select then second-click opens */
                explorer_activate_node(st, clicked);
            } else if (clicked == st->selected_node) {
                explorer_activate_node(st, clicked);
            } else {
                st->selected_node = clicked;
                snprintf(st->status, sizeof(st->status), "Selected '%s' (click again or [Open])",
                         n ? n->name : "");
            }
        }
    }
}

static void explorer_key(wm_window_t *win, const key_event_t *ev) {
    explorer_state_t *st = (explorer_state_t *)win->app_data;
    if (!st || !ev->pressed) return;

    if (st->prompt_mode != 0) {
        size_t len = strlen(st->input_name);
        if (ev->key == '\n') {
            explorer_commit_create(st);
        } else if (ev->key == 27) {
            st->prompt_mode = 0;
        } else if (ev->key == '\b' && len > 0) {
            st->input_name[len - 1] = '\0';
        } else if (ev->key >= 0x20 && ev->key < 0x7F && ev->key != '/' && len + 1 < FS_MAX_NAME) {
            st->input_name[len]     = (char)ev->key;
            st->input_name[len + 1] = '\0';
        }
        return;
    }

    if (ev->key == '\n' && st->selected_node >= 0) {
        explorer_activate_node(st, st->selected_node);
    } else if (ev->key == '\b') {
        const fs_node_t *cur = fs_get_node(st->cwd_idx);
        if (cur) st->cwd_idx = cur->parent;
        st->selected_node = -1;
    }
}

static void explorer_close(wm_window_t *win) {
    if (win->app_data) {
        kfree(win->app_data);
        win->app_data = NULL;
    }
}

wm_window_t *app_explorer_open(const char *dirpath) {
    wm_window_t *existing = wm_find_by_app(APP_EXPLORER);
    if (existing) {
        wm_focus_window(existing);
        if (dirpath && *dirpath && existing->app_data) {
            int idx = fs_resolve(dirpath);
            if (idx >= 0) ((explorer_state_t *)existing->app_data)->cwd_idx = idx;
        }
        return existing;
    }

    explorer_state_t *st = (explorer_state_t *)kzalloc(sizeof(explorer_state_t));
    if (!st) return NULL;

    int start_idx = (dirpath && *dirpath) ? fs_resolve(dirpath) : FS_ROOT_IDX;
    st->cwd_idx       = (start_idx >= 0) ? start_idx : FS_ROOT_IDX;
    st->selected_node = -1;
    strcpy(st->status, "Click a folder to enter, or click a file to open in Notepad/Paint");

    return wm_create_window(APP_EXPLORER, "File Explorer",
                            110, 62, 590, 410, RGB(228, 168, 42),
                            explorer_draw, explorer_mouse, explorer_key, explorer_close, st);
}
