#include <apps.h>
#include <vbe.h>
#include <log.h>
#include <memory.h>
#include <string.h>

typedef struct log_app_state {
    log_level_t filter_level;
    bool        auto_scroll;
    int         scroll_idx;
    uint32_t    seen_rev;
    char        status[64];
} log_app_state_t;

static int collect_filtered_indices(log_level_t min_lvl, uint16_t *out_idx, int max_out) {
    uint32_t total = klog_count();
    int n = 0;
    for (uint32_t i = 0; i < total && n < max_out; i++) {
        klog_entry_t e;
        if (klog_get_entry(i, &e) && e.level >= min_lvl) {
            out_idx[n++] = (uint16_t)i;
        }
    }
    return n;
}

static void log_app_draw(wm_window_t *win, int cx, int cy, int cw, int ch) {
    log_app_state_t *st = (log_app_state_t *)win->app_data;
    if (!st) return;

    /* Toolbar */
    vbe_fill_rect(cx, cy, cw, 34, RGB(26, 34, 50));
    vbe_draw_hline(cx, cy + 34, cw, RGB(50, 66, 90));

    ui_button(cx + 6,   cy + 5, 44, 24, "ALL",   (st->filter_level == LOG_DEBUG) ? RGB(38,142,198) : RGB(42,54,76), RGB(255,255,255), -1,-1,false);
    ui_button(cx + 54,  cy + 5, 52, 24, "INFO+", (st->filter_level == LOG_INFO)  ? RGB(38,142,198) : RGB(42,54,76), RGB(255,255,255), -1,-1,false);
    ui_button(cx + 110, cy + 5, 54, 24, "WARN+", (st->filter_level == LOG_WARN)  ? RGB(180,118,28) : RGB(42,54,76), RGB(255,255,255), -1,-1,false);
    ui_button(cx + 168, cy + 5, 50, 24, "ERR+",  (st->filter_level == LOG_ERROR) ? RGB(172,48,60)  : RGB(42,54,76), RGB(255,255,255), -1,-1,false);

    ui_button(cx + 226, cy + 5, 66, 24, st->auto_scroll ? "Follow" : "Paused",
              st->auto_scroll ? RGB(30, 122, 88) : RGB(62, 72, 90), RGB(255,255,255), -1,-1,false);
    ui_button(cx + 296, cy + 5, 56, 24, "Sync",  RGB(44, 60, 86),  RGB(240,248,255), -1,-1,false);
    ui_button(cx + 356, cy + 5, 52, 24, "+Warn", RGB(132, 92, 28), RGB(255,245,220), -1,-1,false);
    ui_button(cx + 412, cy + 5, 54, 24, "Clear", RGB(126, 46, 58), RGB(255,235,235), -1,-1,false);

    ui_button(cx + cw - 64, cy + 5, 26, 24, "^", RGB(44, 58, 82), RGB(255,255,255), -1,-1,false);
    ui_button(cx + cw - 34, cy + 5, 26, 24, "v", RGB(44, 58, 82), RGB(255,255,255), -1,-1,false);

    /* Log Rows */
    int body_y = cy + 35;
    int body_h = ch - 35 - 24;
    vbe_fill_rect(cx, body_y, cw, body_h, RGB(11, 15, 23));

    uint16_t indices[KLOG_MAX_ENTRIES];
    int total = collect_filtered_indices(st->filter_level, indices, KLOG_MAX_ENTRIES);
    int vis_rows = (body_h - 8) / 19;
    if (vis_rows < 1) vis_rows = 1;

    uint32_t rev = klog_revision();
    if (st->auto_scroll && rev != st->seen_rev) {
        st->scroll_idx = (total > vis_rows) ? (total - vis_rows) : 0;
        st->seen_rev   = rev;
    }
    if (st->scroll_idx > total - vis_rows) st->scroll_idx = total - vis_rows;
    if (st->scroll_idx < 0) st->scroll_idx = 0;

    for (int r = 0; r < vis_rows; r++) {
        int pos = st->scroll_idx + r;
        if (pos >= total) break;

        klog_entry_t e;
        if (!klog_get_entry(indices[pos], &e)) continue;

        int ry = body_y + 4 + r * 19;
        if ((r & 1) == 1) {
            vbe_fill_rect(cx + 2, ry - 1, cw - 4, 18, RGB(15, 21, 32));
        }

        char ts[20];
        snprintf(ts, sizeof(ts), "%4u.%03u", e.tick_ms / 1000U, e.tick_ms % 1000U);
        vbe_draw_text(cx + 8, ry, ts, RGB(118, 142, 170));

        uint32_t lcol = klog_level_color(e.level);
        vbe_draw_text(cx + 80, ry, klog_level_name(e.level), lcol);

        vbe_draw_text_clipped(cx + 132, ry, 72, e.tag, RGB(164, 212, 248));
        vbe_draw_text_clipped(cx + 208, ry, cw - 216, e.msg,
                              (e.level >= LOG_WARN) ? lcol : RGB(226, 236, 246));
    }

    /* Status Footer */
    int sy = cy + ch - 24;
    vbe_fill_rect(cx, sy, cw, 24, RGB(24, 32, 46));
    vbe_draw_hline(cx, sy, cw, RGB(48, 64, 88));

    char sbar[112];
    snprintf(sbar, sizeof(sbar), "Showing %d / %u entries  |  %s",
             total, klog_count(), st->status);
    vbe_draw_text_clipped(cx + 8, sy + 4, cw - 16, sbar, RGB(168, 194, 222));
}

static void log_app_mouse(wm_window_t *win, int lx, int ly, int cw, int ch, const mouse_state_t *ms) {
    (void)ch;
    log_app_state_t *st = (log_app_state_t *)win->app_data;
    if (!st || !ms->left_pressed) return;

    if (ly >= 5 && ly < 29) {
        if (lx >= 6 && lx < 50)        { st->filter_level = LOG_DEBUG; st->seen_rev = 0; return; }
        if (lx >= 54 && lx < 106)      { st->filter_level = LOG_INFO;  st->seen_rev = 0; return; }
        if (lx >= 110 && lx < 164)     { st->filter_level = LOG_WARN;  st->seen_rev = 0; return; }
        if (lx >= 168 && lx < 218)     { st->filter_level = LOG_ERROR; st->seen_rev = 0; return; }
        if (lx >= 226 && lx < 292)     { st->auto_scroll = !st->auto_scroll; st->seen_rev = 0; return; }
        if (lx >= 296 && lx < 352) {
            if (klog_sync_to_fs()) strcpy(st->status, "Saved to /logs/kernel.log");
            return;
        }
        if (lx >= 356 && lx < 408) {
            KLOG_WARN("TEST", "Sample warning logged from System Log Viewer");
            return;
        }
        if (lx >= 412 && lx < 466) {
            klog_clear();
            strcpy(st->status, "Ring buffer cleared");
            return;
        }
        if (lx >= cw - 64 && lx < cw - 38) {
            st->auto_scroll = false;
            st->scroll_idx -= 4;
            return;
        }
        if (lx >= cw - 34 && lx < cw - 8) {
            st->scroll_idx += 4;
            return;
        }
    }
}

static void log_app_key(wm_window_t *win, const key_event_t *ev) {
    log_app_state_t *st = (log_app_state_t *)win->app_data;
    if (!st || !ev->pressed) return;

    if (ev->key == KEY_UP)        { st->auto_scroll = false; st->scroll_idx--; }
    else if (ev->key == KEY_DOWN) { st->scroll_idx++; }
    else if (ev->key == KEY_PGUP) { st->auto_scroll = false; st->scroll_idx -= 10; }
    else if (ev->key == KEY_PGDN) { st->scroll_idx += 10; }
    else if (ev->key == KEY_HOME) { st->auto_scroll = false; st->scroll_idx = 0; }
    else if (ev->key == KEY_END)  { st->auto_scroll = true;  st->seen_rev = 0; }
}

static void log_app_close(wm_window_t *win) {
    if (win->app_data) {
        kfree(win->app_data);
        win->app_data = NULL;
    }
}

wm_window_t *app_log_open(void) {
    wm_window_t *existing = wm_find_by_app(APP_LOG);
    if (existing) {
        wm_focus_window(existing);
        return existing;
    }

    log_app_state_t *st = (log_app_state_t *)kzalloc(sizeof(log_app_state_t));
    if (!st) return NULL;
    st->filter_level = LOG_DEBUG;
    st->auto_scroll  = true;
    strcpy(st->status, "Mirroring COM1 & /logs/kernel.log");

    return wm_create_window(APP_LOG, "System Log",
                            150, 96, 610, 390, RGB(58, 162, 224),
                            log_app_draw, log_app_mouse, log_app_key, log_app_close, st);
}
