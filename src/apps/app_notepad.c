#include <apps.h>
#include <vbe.h>
#include <fs.h>
#include <memory.h>
#include <string.h>
#include <timer.h>
#include <log.h>

#define NOTEPAD_BUF_MAX 8192

typedef struct notepad_state {
    char   filepath[FS_MAX_PATH];
    char   text[NOTEPAD_BUF_MAX];
    size_t len;
    size_t cursor;
    int    scroll_line;
    bool   editing_path;
    bool   modified;
    char   status_msg[64];
    int    last_mx;
    int    last_my;
} notepad_state_t;

static void notepad_load_file(notepad_state_t *st, const char *path) {
    if (!st || !path || !*path) return;
    strncpy(st->filepath, path, sizeof(st->filepath) - 1);
    st->filepath[sizeof(st->filepath) - 1] = '\0';

    int n = fs_read_file(path, st->text, NOTEPAD_BUF_MAX - 1);
    if (n >= 0) {
        st->text[n]     = '\0';
        st->len         = (size_t)n;
        st->cursor      = 0;
        st->scroll_line = 0;
        st->modified    = false;
        snprintf(st->status_msg, sizeof(st->status_msg), "Loaded %d bytes", n);
        KLOG_INFO("NOTEPAD", "Opened %s (%d bytes)", path, n);
    } else {
        st->text[0]     = '\0';
        st->len         = 0;
        st->cursor      = 0;
        st->scroll_line = 0;
        st->modified    = false;
        snprintf(st->status_msg, sizeof(st->status_msg), "New file: %s", path);
    }
}

static void notepad_save_file(notepad_state_t *st) {
    if (!st || !st->filepath[0]) return;
    if (fs_write_file(st->filepath, st->text, (uint32_t)st->len)) {
        st->modified = false;
        snprintf(st->status_msg, sizeof(st->status_msg), "Saved %u bytes", (uint32_t)st->len);
        KLOG_OK("NOTEPAD", "Saved %s (%u bytes)", st->filepath, (uint32_t)st->len);
    } else {
        snprintf(st->status_msg, sizeof(st->status_msg), "Save failed (check path)");
        KLOG_ERR("NOTEPAD", "Failed to save %s", st->filepath);
    }
}

static void notepad_cursor_line_col(const notepad_state_t *st, int *out_line, int *out_col) {
    int line = 0, col = 0;
    for (size_t i = 0; i < st->cursor && i < st->len; i++) {
        if (st->text[i] == '\n') {
            line++;
            col = 0;
        } else {
            col++;
        }
    }
    *out_line = line;
    *out_col  = col;
}

static size_t notepad_offset_for_line_col(const notepad_state_t *st, int target_line, int target_col) {
    if (target_line < 0) target_line = 0;
    int line = 0;
    size_t i = 0;
    while (i < st->len && line < target_line) {
        if (st->text[i] == '\n') line++;
        i++;
    }
    int col = 0;
    while (i < st->len && st->text[i] != '\n' && col < target_col) {
        i++;
        col++;
    }
    return i;
}

static void notepad_ensure_visible(notepad_state_t *st, int vis_lines) {
    if (vis_lines < 1) vis_lines = 1;
    int cur_line, cur_col;
    notepad_cursor_line_col(st, &cur_line, &cur_col);
    if (cur_line < st->scroll_line) {
        st->scroll_line = cur_line;
    } else if (cur_line >= st->scroll_line + vis_lines) {
        st->scroll_line = cur_line - vis_lines + 1;
    }
    if (st->scroll_line < 0) st->scroll_line = 0;
}

static void notepad_draw(wm_window_t *win, int cx, int cy, int cw, int ch) {
    notepad_state_t *st = (notepad_state_t *)win->app_data;
    if (!st) return;

    int mx = st->last_mx;
    int my = st->last_my;

    /* Toolbar */
    vbe_fill_rect(cx, cy, cw, 32, RGB(28, 36, 52));
    vbe_draw_hline(cx, cy + 32, cw, RGB(52, 68, 92));

    ui_button(cx + 6,   cy + 4, 48, 24, "New",   RGB(44, 58, 82),  RGB(235, 245, 255), cx + mx, cy + my, false);
    ui_button(cx + 58,  cy + 4, 52, 24, "Open",  RGB(44, 58, 82),  RGB(235, 245, 255), cx + mx, cy + my, false);
    ui_button(cx + 114, cy + 4, 52, 24, "Save",  RGB(32, 128, 92), RGB(255, 255, 255), cx + mx, cy + my, false);
    ui_button(cx + 170, cy + 4, 56, 24, "Clear", RGB(112, 48, 58), RGB(255, 240, 240), cx + mx, cy + my, false);

    /* Editable File Path Box */
    int px = cx + 234;
    int pw = cw - 306;
    if (pw > 60) {
        vbe_fill_rect(px, cy + 4, pw, 24, st->editing_path ? RGB(12, 22, 38) : RGB(18, 26, 40));
        vbe_draw_rect(px, cy + 4, pw, 24, st->editing_path ? RGB(56, 202, 248) : RGB(68, 86, 112));
        vbe_draw_text_clipped(px + 6, cy + 8, pw - 12, st->filepath, RGB(220, 238, 255));
    }

    ui_button(cx + cw - 66, cy + 4, 28, 24, "^", RGB(44, 58, 82), RGB(235, 245, 255), cx + mx, cy + my, false);
    ui_button(cx + cw - 34, cy + 4, 28, 24, "v", RGB(44, 58, 82), RGB(235, 245, 255), cx + mx, cy + my, false);

    /* Editor Body */
    int body_y = cy + 33;
    int body_h = ch - 33 - 22;
    int gutter_w = 40;

    vbe_fill_rect(cx, body_y, gutter_w, body_h, RGB(20, 26, 38));
    vbe_fill_rect(cx + gutter_w, body_y, cw - gutter_w, body_h, RGB(14, 19, 28));
    vbe_draw_vline(cx + gutter_w, body_y, body_h, RGB(46, 60, 82));

    int vis_lines = body_h / 18;
    int cur_line, cur_col;
    notepad_cursor_line_col(st, &cur_line, &cur_col);

    /* Render visible lines */
    int line_no = 0;
    size_t idx = 0;
    while (idx < st->len && line_no < st->scroll_line) {
        if (st->text[idx] == '\n') line_no++;
        idx++;
    }

    int max_cols = (cw - gutter_w - 14) / FONT_WIDTH;
    if (max_cols < 1) max_cols = 1;

    for (int row = 0; row < vis_lines; row++) {
        int abs_line = st->scroll_line + row;
        int ry = body_y + 4 + row * 18;

        if (abs_line == cur_line && !st->editing_path) {
            vbe_fill_rect(cx + gutter_w + 1, ry - 1, cw - gutter_w - 2, 18, RGB(22, 32, 48));
        }

        /* Gutter line number */
        if (idx <= st->len && (abs_line == 0 || idx < st->len || abs_line <= cur_line)) {
            char lnum[12];
            snprintf(lnum, sizeof(lnum), "%3d", abs_line + 1);
            vbe_draw_text(cx + 6, ry, lnum, (abs_line == cur_line) ? RGB(96, 206, 250) : RGB(100, 120, 146));
        }

        int col = 0;
        while (idx < st->len && st->text[idx] != '\n') {
            if (col < max_cols) {
                char c = st->text[idx];
                if (c == '\t') c = ' ';
                vbe_draw_char(cx + gutter_w + 8 + col * FONT_WIDTH, ry, c, RGB(230, 238, 248));
            }
            col++;
            idx++;
        }
        if (idx < st->len && st->text[idx] == '\n') {
            idx++;
        } else if (idx >= st->len && abs_line > cur_line) {
            break;
        }
    }

    /* Blinking text cursor */
    if (!st->editing_path && ((timer_get_ticks() / 420U) & 1U) == 0) {
        int rel_row = cur_line - st->scroll_line;
        if (rel_row >= 0 && rel_row < vis_lines && cur_col < max_cols) {
            int caret_x = cx + gutter_w + 8 + cur_col * FONT_WIDTH;
            int caret_y = body_y + 4 + rel_row * 18;
            vbe_fill_rect(caret_x, caret_y, 2, 16, RGB(72, 218, 255));
        }
    }

    /* Status Bar */
    int sy = cy + ch - 22;
    vbe_fill_rect(cx, sy, cw, 22, RGB(24, 32, 46));
    vbe_draw_hline(cx, sy, cw, RGB(48, 64, 88));

    char sbar[128];
    snprintf(sbar, sizeof(sbar), "Ln %d, Col %d  |  %u B%s  |  %s",
             cur_line + 1, cur_col + 1, (uint32_t)st->len,
             st->modified ? " [Modified*]" : "", st->status_msg);
    vbe_draw_text_clipped(cx + 8, sy + 3, cw - 16, sbar, RGB(168, 194, 222));
}

static void notepad_mouse(wm_window_t *win, int lx, int ly, int cw, int ch, const mouse_state_t *ms) {
    notepad_state_t *st = (notepad_state_t *)win->app_data;
    if (!st) return;
    st->last_mx = lx;
    st->last_my = ly;

    if (!ms->left_pressed) return;

    /* Toolbar buttons */
    if (ly >= 4 && ly < 28) {
        if (lx >= 6 && lx < 54) {
            strcpy(st->filepath, "/docs/untitled.txt");
            st->text[0] = '\0';
            st->len = 0;
            st->cursor = 0;
            st->scroll_line = 0;
            st->modified = false;
            st->editing_path = false;
            strcpy(st->status_msg, "New buffer");
            return;
        }
        if (lx >= 58 && lx < 110) {
            st->editing_path = false;
            notepad_load_file(st, st->filepath);
            return;
        }
        if (lx >= 114 && lx < 166) {
            st->editing_path = false;
            notepad_save_file(st);
            return;
        }
        if (lx >= 170 && lx < 226) {
            st->text[0] = '\0';
            st->len = 0;
            st->cursor = 0;
            st->scroll_line = 0;
            st->modified = true;
            strcpy(st->status_msg, "Cleared");
            return;
        }
        if (lx >= 234 && lx < cw - 72) {
            st->editing_path = true;
            strcpy(st->status_msg, "Type file path, then Enter or [Open]/[Save]");
            return;
        }
        if (lx >= cw - 66 && lx < cw - 38) {
            if (st->scroll_line > 0) st->scroll_line -= 3;
            if (st->scroll_line < 0) st->scroll_line = 0;
            return;
        }
        if (lx >= cw - 34 && lx < cw - 6) {
            st->scroll_line += 3;
            return;
        }
    }

    /* Click inside text editor area -> place cursor */
    int body_y = 33;
    int body_h = ch - 33 - 22;
    if (ly >= body_y && ly < body_y + body_h && lx >= 40) {
        st->editing_path = false;
        int clicked_row = (ly - body_y - 4) / 18;
        int clicked_col = (lx - 48) / FONT_WIDTH;
        if (clicked_col < 0) clicked_col = 0;
        st->cursor = notepad_offset_for_line_col(st, st->scroll_line + clicked_row, clicked_col);
    }
}

static void notepad_key(wm_window_t *win, const key_event_t *ev) {
    notepad_state_t *st = (notepad_state_t *)win->app_data;
    if (!st || !ev->pressed) return;

    if (ev->ctrl && (ev->key == 's' || ev->key == 'S')) {
        st->editing_path = false;
        notepad_save_file(st);
        return;
    }

    if (st->editing_path) {
        size_t plen = strlen(st->filepath);
        if (ev->key == '\n') {
            st->editing_path = false;
            notepad_load_file(st, st->filepath);
        } else if (ev->key == 27) {
            st->editing_path = false;
        } else if (ev->key == '\b' && plen > 0) {
            st->filepath[plen - 1] = '\0';
        } else if (ev->key >= 0x20 && ev->key < 0x7F && plen + 1 < sizeof(st->filepath)) {
            st->filepath[plen]     = (char)ev->key;
            st->filepath[plen + 1] = '\0';
        }
        return;
    }

    int vis_lines = (win->h - WM_TITLEBAR_H - 58) / 18;
    int cur_line, cur_col;
    notepad_cursor_line_col(st, &cur_line, &cur_col);

    if (ev->key == KEY_LEFT) {
        if (st->cursor > 0) st->cursor--;
    } else if (ev->key == KEY_RIGHT) {
        if (st->cursor < st->len) st->cursor++;
    } else if (ev->key == KEY_UP) {
        if (cur_line > 0) st->cursor = notepad_offset_for_line_col(st, cur_line - 1, cur_col);
    } else if (ev->key == KEY_DOWN) {
        st->cursor = notepad_offset_for_line_col(st, cur_line + 1, cur_col);
    } else if (ev->key == KEY_HOME) {
        st->cursor = notepad_offset_for_line_col(st, cur_line, 0);
    } else if (ev->key == KEY_END) {
        st->cursor = notepad_offset_for_line_col(st, cur_line, 9999);
    } else if (ev->key == KEY_PGUP) {
        int nl = (cur_line > 10) ? (cur_line - 10) : 0;
        st->cursor = notepad_offset_for_line_col(st, nl, cur_col);
    } else if (ev->key == KEY_PGDN) {
        st->cursor = notepad_offset_for_line_col(st, cur_line + 10, cur_col);
    } else if (ev->key == '\b') {
        if (st->cursor > 0) {
            memmove(&st->text[st->cursor - 1], &st->text[st->cursor], st->len - st->cursor + 1);
            st->cursor--;
            st->len--;
            st->modified = true;
        }
    } else if (ev->key == KEY_DELETE) {
        if (st->cursor < st->len) {
            memmove(&st->text[st->cursor], &st->text[st->cursor + 1], st->len - st->cursor);
            st->len--;
            st->modified = true;
        }
    } else if (ev->key == '\t') {
        if (st->len + 4 < NOTEPAD_BUF_MAX) {
            memmove(&st->text[st->cursor + 4], &st->text[st->cursor], st->len - st->cursor + 1);
            memcpy(&st->text[st->cursor], "    ", 4);
            st->cursor += 4;
            st->len += 4;
            st->modified = true;
        }
    } else if (ev->key == '\n' || (ev->key >= 0x20 && ev->key < 0x7F)) {
        if (st->len + 1 < NOTEPAD_BUF_MAX) {
            memmove(&st->text[st->cursor + 1], &st->text[st->cursor], st->len - st->cursor + 1);
            st->text[st->cursor++] = (char)ev->key;
            st->len++;
            st->modified = true;
        }
    }

    notepad_ensure_visible(st, vis_lines);
}

static void notepad_close(wm_window_t *win) {
    if (win->app_data) {
        kfree(win->app_data);
        win->app_data = NULL;
    }
}

wm_window_t *app_notepad_open(const char *filepath) {
    wm_window_t *existing = wm_find_by_app(APP_NOTEPAD);
    if (existing) {
        wm_focus_window(existing);
        if (filepath && *filepath && existing->app_data) {
            notepad_load_file((notepad_state_t *)existing->app_data, filepath);
        }
        return existing;
    }

    notepad_state_t *st = (notepad_state_t *)kzalloc(sizeof(notepad_state_t));
    if (!st) return NULL;

    notepad_load_file(st, (filepath && *filepath) ? filepath : "/docs/welcome.txt");

    return wm_create_window(APP_NOTEPAD, "Notepad",
                            130, 56, 620, 440, RGB(44, 152, 228),
                            notepad_draw, notepad_mouse, notepad_key, notepad_close, st);
}
