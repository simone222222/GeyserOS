#include <apps.h>
#include <vbe.h>
#include <gysh.h>
#include <memory.h>
#include <string.h>
#include <timer.h>

#define TERM_SCROLLBACK 96
#define TERM_COLS_MAX   96

typedef struct terminal_state {
    gysh_session_t sh;
    char           lines[TERM_SCROLLBACK][TERM_COLS_MAX];
    gysh_color_t   colors[TERM_SCROLLBACK];
    int            line_count;
    int            cur_col;
    int            scroll_back; /* 0 = bottom (live) */
    char           input[GYSH_MAX_LINE];
    int            hist_nav;
} terminal_state_t;

static uint32_t term_vbe_color(gysh_color_t col) {
    switch (col) {
        case GYSH_COL_PROMPT:  return RGB(82,  238, 158);
        case GYSH_COL_ACCENT:  return RGB(86,  212, 255);
        case GYSH_COL_OK:      return RGB(92,  238, 148);
        case GYSH_COL_WARN:    return RGB(255, 204, 82);
        case GYSH_COL_ERR:     return RGB(255, 98,  104);
        case GYSH_COL_MUTED:   return RGB(136, 158, 184);
        default:               return RGB(226, 236, 246);
    }
}

static void term_newline(terminal_state_t *st, gysh_color_t col) {
    if (st->line_count < TERM_SCROLLBACK) {
        st->lines[st->line_count][0] = '\0';
        st->colors[st->line_count]   = col;
        st->line_count++;
    } else {
        for (int i = 1; i < TERM_SCROLLBACK; i++) {
            memcpy(st->lines[i - 1], st->lines[i], TERM_COLS_MAX);
            st->colors[i - 1] = st->colors[i];
        }
        st->lines[TERM_SCROLLBACK - 1][0] = '\0';
        st->colors[TERM_SCROLLBACK - 1]   = col;
    }
    st->cur_col = 0;
}

static void term_clear_cb(void *userdata) {
    terminal_state_t *st = (terminal_state_t *)userdata;
    if (!st) return;
    st->line_count  = 0;
    st->cur_col     = 0;
    st->scroll_back = 0;
    term_newline(st, GYSH_COL_DEFAULT);
}

static void term_out_cb(void *userdata, const char *text, gysh_color_t col) {
    terminal_state_t *st = (terminal_state_t *)userdata;
    if (!st || !text) return;

    if (st->line_count == 0) {
        term_newline(st, col);
    }

    while (*text) {
        char c = *text++;
        if (c == '\r') continue;
        if (c == '\n') {
            term_newline(st, GYSH_COL_DEFAULT);
            continue;
        }
        int row = st->line_count - 1;
        if (st->cur_col == 0) {
            st->colors[row] = col;
        }
        if (st->cur_col >= TERM_COLS_MAX - 2) {
            term_newline(st, col);
            row = st->line_count - 1;
        }
        st->lines[row][st->cur_col++] = c;
        st->lines[row][st->cur_col]   = '\0';
    }
    st->scroll_back = 0;
}

static void terminal_draw(wm_window_t *win, int cx, int cy, int cw, int ch) {
    terminal_state_t *st = (terminal_state_t *)win->app_data;
    if (!st) return;

    vbe_fill_rect(cx, cy, cw, ch, RGB(10, 14, 22));

    int max_vis = (ch - 30) / 18;
    if (max_vis < 2) max_vis = 2;

    int total = st->line_count;
    if (total > 0 && st->lines[total - 1][0] == '\0') {
        total--;
    }

    int end_line = total - st->scroll_back;
    if (end_line > total) end_line = total;
    if (end_line < 0) end_line = 0;
    int start_line = (end_line > max_vis) ? (end_line - max_vis) : 0;

    int y = cy + 6;
    for (int i = start_line; i < end_line; i++) {
        vbe_draw_text_clipped(cx + 8, y, cw - 16, st->lines[i], term_vbe_color(st->colors[i]));
        y += 18;
    }

    /* Active Prompt & Input Line */
    if (st->scroll_back == 0) {
        char prompt[64];
        gysh_format_prompt(&st->sh, prompt, sizeof(prompt));
        vbe_draw_text(cx + 8, y, prompt, RGB(82, 238, 158));

        int px = cx + 8 + (int)strlen(prompt) * FONT_WIDTH;
        vbe_draw_text_clipped(px, y, cw - (px - cx) - 12, st->input, RGB(242, 248, 255));

        if (((timer_get_ticks() / 420U) & 1U) == 0) {
            int cur_x = px + (int)strlen(st->input) * FONT_WIDTH;
            if (cur_x < cx + cw - 12) {
                vbe_fill_rect(cur_x, y + 1, FONT_WIDTH, FONT_HEIGHT - 2, RGB(82, 238, 158));
            }
        }
    } else {
        vbe_draw_text(cx + 8, cy + ch - 20, "[Scrollback active - press PgDn or Enter to jump to live prompt]",
                      RGB(255, 202, 82));
    }
}

static void terminal_key(wm_window_t *win, const key_event_t *ev) {
    terminal_state_t *st = (terminal_state_t *)win->app_data;
    if (!st || !ev->pressed) return;

    if (ev->key == KEY_PGUP) {
        if (st->scroll_back + 6 < st->line_count) st->scroll_back += 6;
        return;
    }
    if (ev->key == KEY_PGDN) {
        st->scroll_back = (st->scroll_back > 6) ? (st->scroll_back - 6) : 0;
        return;
    }

    st->scroll_back = 0;
    size_t len = strlen(st->input);

    if (ev->key == '\n') {
        char prompt[64];
        gysh_format_prompt(&st->sh, prompt, sizeof(prompt));
        char echo[GYSH_MAX_LINE + 72];
        snprintf(echo, sizeof(echo), "%s%s\n", prompt, st->input);
        term_out_cb(st, echo, GYSH_COL_PROMPT);

        gysh_execute(&st->sh, st->input);
        st->input[0] = '\0';
        st->hist_nav = -1;
    }
    else if (ev->key == '\b') {
        if (len > 0) st->input[len - 1] = '\0';
    }
    else if (ev->key == '\t') {
        gysh_tab_complete(&st->sh, st->input, sizeof(st->input));
    }
    else if (ev->key == KEY_UP && st->sh.history_count > 0) {
        if (st->hist_nav < 0) st->hist_nav = st->sh.history_count - 1;
        else if (st->hist_nav > 0) st->hist_nav--;
        strcpy(st->input, st->sh.history[st->hist_nav]);
    }
    else if (ev->key == KEY_DOWN && st->sh.history_count > 0) {
        if (st->hist_nav >= 0 && st->hist_nav + 1 < st->sh.history_count) {
            st->hist_nav++;
            strcpy(st->input, st->sh.history[st->hist_nav]);
        } else {
            st->hist_nav = -1;
            st->input[0] = '\0';
        }
    }
    else if (ev->ctrl && (ev->key == 'l' || ev->key == 'L')) {
        term_clear_cb(st);
    }
    else if (ev->ctrl && (ev->key == 'c' || ev->key == 'C')) {
        term_out_cb(st, "^C\n", GYSH_COL_WARN);
        st->input[0] = '\0';
    }
    else if (ev->key >= 0x20 && ev->key < 0x7F && len + 1 < sizeof(st->input)) {
        st->input[len]     = (char)ev->key;
        st->input[len + 1] = '\0';
    }
}

static void terminal_close(wm_window_t *win) {
    if (win->app_data) {
        kfree(win->app_data);
        win->app_data = NULL;
    }
}

wm_window_t *app_terminal_open(void) {
    wm_window_t *existing = wm_find_by_app(APP_GYSH);
    if (existing) {
        wm_focus_window(existing);
        return existing;
    }

    terminal_state_t *st = (terminal_state_t *)kzalloc(sizeof(terminal_state_t));
    if (!st) return NULL;
    st->hist_nav = -1;

    gysh_init(&st->sh, false, term_out_cb, term_clear_cb, st);
    gysh_print_banner(&st->sh);

    return wm_create_window(APP_GYSH, "gysh Terminal",
                            175, 108, 600, 380, RGB(34, 168, 128),
                            terminal_draw, NULL, terminal_key, terminal_close, st);
}
