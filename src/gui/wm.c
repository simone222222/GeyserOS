#include <wm.h>
#include <apps.h>
#include <vbe.h>
#include <timer.h>
#include <memory.h>
#include <string.h>
#include <log.h>
#include <cpu.h>
#include <emergency.h>

#define MAX_WALLPAPER_PIXELS (1280U * 800U)

typedef struct desktop_icon {
    app_id_t    app;
    const char *label;
} desktop_icon_t;

static const desktop_icon_t g_desk_icons[] = {
    { APP_EXPLORER, "Files"     },
    { APP_NOTEPAD,  "Notepad"   },
    { APP_PAINT,    "Paint"     },
    { APP_GYSH,     "gysh"      },
    { APP_LOG,      "SysLog"    },
    { APP_SETTINGS, "Settings"  }
};

static wm_window_t     g_windows[WM_MAX_WINDOWS];
static int             g_zorder[WM_MAX_WINDOWS]; /* Slots bottom -> top */
static int             g_zcount           = 0;
static int             g_next_win_id      = 1;

static int             g_drag_slot        = -1;
static int             g_drag_off_x       = 0;
static int             g_drag_off_y       = 0;

static bool            g_start_open       = false;
static bool            g_req_emergency    = false;
static int             g_live_mx          = 0;
static int             g_live_my          = 0;

static desktop_theme_t g_theme;
static uint32_t       *g_wallpaper_cache  = NULL;
static uint32_t        g_wp_cached_w      = 0;
static uint32_t        g_wp_cached_h      = 0;
static wallpaper_style_t g_wp_cached_style = (wallpaper_style_t)99;

static uint32_t        g_fps_value        = 60;
static uint32_t        g_fps_frames       = 0;
static uint32_t        g_fps_last_sec     = 0;

/* Crisp 12x18 mouse pointer bitmap (1=border, 2=fill) */
static const uint8_t g_cursor_bmp[18][12] = {
    {1,0,0,0,0,0,0,0,0,0,0,0},
    {1,1,0,0,0,0,0,0,0,0,0,0},
    {1,2,1,0,0,0,0,0,0,0,0,0},
    {1,2,2,1,0,0,0,0,0,0,0,0},
    {1,2,2,2,1,0,0,0,0,0,0,0},
    {1,2,2,2,2,1,0,0,0,0,0,0},
    {1,2,2,2,2,2,1,0,0,0,0,0},
    {1,2,2,2,2,2,2,1,0,0,0,0},
    {1,2,2,2,2,2,2,2,1,0,0,0},
    {1,2,2,2,2,2,2,2,2,1,0,0},
    {1,2,2,2,2,2,2,2,2,2,1,0},
    {1,2,2,2,2,2,2,1,1,1,1,0},
    {1,2,2,2,1,2,2,1,0,0,0,0},
    {1,2,2,1,0,1,2,2,1,0,0,0},
    {1,2,1,0,0,1,2,2,1,0,0,0},
    {1,1,0,0,0,0,1,2,2,1,0,0},
    {1,0,0,0,0,0,1,2,2,1,0,0},
    {0,0,0,0,0,0,0,1,1,0,0,0}
};

static bool pt_in_rect(int px, int py, int rx, int ry, int rw, int rh) {
    return (px >= rx && px < rx + rw && py >= ry && py < ry + rh);
}

desktop_theme_t *wm_get_theme(void) {
    return &g_theme;
}

uint32_t wm_get_fps(void) {
    return g_fps_value;
}

void wm_request_emergency(void) {
    g_req_emergency = true;
}

void wm_set_accent_preset(int preset) {
    switch (preset) {
        case 0: /* Cyan Geyser */
            g_theme.accent      = RGB(36, 178, 232);
            g_theme.accent_dark = RGB(20, 108, 152);
            break;
        case 1: /* Emerald */
            g_theme.accent      = RGB(42, 192, 128);
            g_theme.accent_dark = RGB(22, 114, 76);
            break;
        case 2: /* Amber Thermal */
            g_theme.accent      = RGB(238, 158, 44);
            g_theme.accent_dark = RGB(148, 92, 20);
            break;
        case 3: /* Violet Nebula */
            g_theme.accent      = RGB(154, 102, 238);
            g_theme.accent_dark = RGB(88, 52, 150);
            break;
        default: /* Crimson Magma */
            g_theme.accent      = RGB(228, 76, 98);
            g_theme.accent_dark = RGB(138, 38, 54);
            break;
    }
}

void ui_draw_icon_app(int x, int y, app_id_t app, int size) {
    int r = (size >= 28) ? 6 : 3;
    switch (app) {
        case APP_EXPLORER:
            vbe_fill_rounded_rect(x, y + size / 6, size, size - size / 6, r, RGB(238, 182, 54));
            vbe_fill_rounded_rect(x, y + size / 10, size / 2, size / 4, 2, RGB(255, 208, 88));
            vbe_fill_rect(x + 3, y + size / 3, size - 6, 2, RGB(255, 240, 190));
            break;
        case APP_NOTEPAD:
            vbe_fill_rounded_rect(x + 2, y, size - 4, size, r, RGB(236, 244, 252));
            vbe_fill_rect(x + 2, y, size - 4, size / 5, RGB(54, 156, 232));
            for (int ly = y + size / 3; ly < y + size - 4; ly += 4) {
                vbe_fill_rect(x + 5, ly, size - 10, 2, RGB(110, 134, 160));
            }
            break;
        case APP_PAINT:
            vbe_fill_rounded_rect(x, y, size, size, r, RGB(44, 52, 74));
            vbe_fill_circle(x + size / 3,     y + size / 3,     size / 6, RGB(255, 92,  92));
            vbe_fill_circle(x + 2 * size / 3, y + size / 3,     size / 6, RGB(76,  218, 128));
            vbe_fill_circle(x + size / 2,     y + 2 * size / 3, size / 6, RGB(64,  188, 255));
            break;
        case APP_GYSH:
            vbe_fill_rounded_rect(x, y, size, size, r, RGB(16, 24, 34));
            vbe_draw_rect(x, y, size, size, RGB(64, 196, 242));
            if (size >= 24) {
                vbe_draw_text(x + 4, y + (size - 16) / 2, ">_", RGB(84, 238, 158));
            } else {
                vbe_fill_rect(x + 4, y + size / 2, size - 8, 2, RGB(84, 238, 158));
            }
            break;
        case APP_LOG:
            vbe_fill_rounded_rect(x, y, size, size, r, RGB(28, 42, 62));
            vbe_draw_rect(x, y, size, size, RGB(96, 172, 238));
            vbe_fill_rect(x + 4, y + size / 4,     size - 8, 2, RGB(82,  228, 140));
            vbe_fill_rect(x + 4, y + size / 2,     size - 8, 2, RGB(255, 200, 76));
            vbe_fill_rect(x + 4, y + 3 * size / 4, size - 8, 2, RGB(255, 96,  96));
            break;
        case APP_SETTINGS:
        default:
            vbe_fill_rounded_rect(x, y, size, size, r, RGB(62, 82, 108));
            vbe_fill_circle(x + size / 2, y + size / 2, size / 3, RGB(188, 208, 230));
            vbe_fill_circle(x + size / 2, y + size / 2, size / 6, RGB(42, 58, 78));
            break;
    }
}

bool ui_button(int x, int y, int w, int h, const char *label, uint32_t bg, uint32_t fg,
               int mx, int my, bool clicked) {
    if (mx < 0 && my < 0 && !g_start_open) {
        mx = g_live_mx;
        my = g_live_my;
    }
    bool hover = pt_in_rect(mx, my, x, y, w, h);
    uint32_t fill = hover ? vbe_blend_color(bg, RGB(255, 255, 255), 38) : bg;
    vbe_fill_rounded_rect(x, y, w, h, 4, fill);
    vbe_draw_rect(x, y, w, h, vbe_blend_color(bg, RGB(255, 255, 255), hover ? 90 : 45));

    if (label) {
        int tw = (int)strlen(label) * FONT_WIDTH;
        int tx = x + (w - tw) / 2;
        int ty = y + (h - FONT_HEIGHT) / 2;
        vbe_draw_text_clipped(tx, ty, w - 4, label, fg);
    }
    return hover && clicked;
}

static void rebuild_wallpaper_cache(void) {
    uint32_t sw = vbe_width();
    uint32_t sh = vbe_height();
    if (!g_wallpaper_cache || sw == 0 || sh == 0 || sw * sh > MAX_WALLPAPER_PIXELS) return;

    uint32_t top, bot, ridge1, ridge2;
    switch (g_theme.wallpaper) {
        case WALLPAPER_OBSIDIAN:
            top = RGB(12, 14, 22); bot = RGB(28, 34, 52);
            ridge1 = RGB(20, 24, 38); ridge2 = RGB(14, 18, 28);
            break;
        case WALLPAPER_SUNSET_THERM:
            top = RGB(42, 18, 54); bot = RGB(176, 78, 54);
            ridge1 = RGB(68, 30, 58); ridge2 = RGB(38, 18, 40);
            break;
        case WALLPAPER_ALPINE_MIST:
            top = RGB(24, 58, 86); bot = RGB(96, 152, 178);
            ridge1 = RGB(44, 84, 110); ridge2 = RGB(28, 58, 80);
            break;
        case WALLPAPER_CLASSIC_TEAL:
            top = RGB(0, 108, 118); bot = RGB(0, 74, 86);
            ridge1 = RGB(0, 88, 98); ridge2 = RGB(0, 62, 72);
            break;
        case WALLPAPER_GEYSER_OCEAN:
        default:
            top = RGB(8, 22, 44); bot = RGB(20, 74, 118);
            ridge1 = RGB(14, 46, 78); ridge2 = RGB(10, 32, 56);
            break;
    }

    /* Render onto backbuffer using primitives then snapshot into cache */
    vbe_reset_clip();
    vbe_fill_gradient_v(0, 0, (int)sw, (int)sh, top, bot);

    /* Geometric mountain horizon silhouettes */
    int base_y = (int)sh - WM_TASKBAR_H;
    for (int x = 0; x < (int)sw; x++) {
        int wave1 = ((x * 3) % 220) - 110;
        if (wave1 < 0) wave1 = -wave1;
        int h1 = 95 + wave1 / 2;
        vbe_draw_vline(x, base_y - h1, h1, ridge1);

        int wave2 = (((x + 90) * 5) % 260) - 130;
        if (wave2 < 0) wave2 = -wave2;
        int h2 = 52 + wave2 / 3;
        vbe_draw_vline(x, base_y - h2, h2, ridge2);
    }

    /* Center subtle GeyserOS watermark emblem */
    int cx = (int)sw / 2;
    int cy = ((int)sh - WM_TASKBAR_H) / 2 - 10;
    vbe_draw_circle(cx, cy, 68, vbe_blend_color(bot, RGB(140, 225, 255), 42));
    vbe_draw_circle(cx, cy, 52, vbe_blend_color(bot, RGB(140, 225, 255), 30));
    const char *wm_txt = "GeyserOS";
    vbe_draw_text_scaled(cx - ((int)strlen(wm_txt) * FONT_WIDTH * 2) / 2,
                         cy - 16, wm_txt,
                         vbe_blend_color(bot, RGB(210, 245, 255), 55), 2);

    const vbe_info_state_t *vi = vbe_get_info();
    memcpy(g_wallpaper_cache, vi->backbuffer, sw * sh * sizeof(uint32_t));
    g_wp_cached_w     = sw;
    g_wp_cached_h     = sh;
    g_wp_cached_style = g_theme.wallpaper;
}

void wm_init(void) {
    memset(g_windows, 0, sizeof(g_windows));
    g_zcount        = 0;
    g_next_win_id   = 1;
    g_drag_slot     = -1;
    g_start_open    = false;
    g_req_emergency = false;

    g_theme.wallpaper        = WALLPAPER_GEYSER_OCEAN;
    g_theme.win_bg           = RGB(22, 28, 40);
    g_theme.panel_bg         = RGB(30, 38, 54);
    g_theme.text_primary     = RGB(234, 242, 250);
    g_theme.text_muted       = RGB(146, 166, 190);
    g_theme.show_fps         = false;
    g_theme.cursor_crosshair = false;
    wm_set_accent_preset(0);

    if (!g_wallpaper_cache) {
        g_wallpaper_cache = (uint32_t *)kmalloc(MAX_WALLPAPER_PIXELS * sizeof(uint32_t));
    }
    g_wp_cached_w = 0;

    KLOG_OK("DESKTOP", "Window Manager & Desktop compositor initialized");
}

void wm_handle_resolution_change(void) {
    uint32_t sw = vbe_width();
    uint32_t sh = vbe_height();
    mouse_set_bounds(sw, sh);
    g_wp_cached_w = 0; /* Force wallpaper rebuild */

    for (int i = 0; i < WM_MAX_WINDOWS; i++) {
        if (!g_windows[i].used) continue;
        if (g_windows[i].maximized) {
            g_windows[i].x = 0;
            g_windows[i].y = 0;
            g_windows[i].w = (int)sw;
            g_windows[i].h = (int)sh - WM_TASKBAR_H;
        } else {
            if (g_windows[i].x + 80 > (int)sw) g_windows[i].x = (int)sw - g_windows[i].w - 16;
            if (g_windows[i].y + 60 > (int)sh) g_windows[i].y = 24;
            if (g_windows[i].x < 0) g_windows[i].x = 8;
        }
    }
}

static int find_slot_of(wm_window_t *win) {
    for (int i = 0; i < WM_MAX_WINDOWS; i++) {
        if (&g_windows[i] == win && g_windows[i].used) return i;
    }
    return -1;
}

void wm_focus_window(wm_window_t *win) {
    int slot = find_slot_of(win);
    if (slot < 0) return;
    win->minimized = false;

    int pos = -1;
    for (int i = 0; i < g_zcount; i++) {
        if (g_zorder[i] == slot) { pos = i; break; }
    }
    if (pos >= 0) {
        for (int i = pos; i < g_zcount - 1; i++) {
            g_zorder[i] = g_zorder[i + 1];
        }
        g_zorder[g_zcount - 1] = slot;
    }
}

wm_window_t *wm_find_by_app(app_id_t app_type) {
    for (int i = g_zcount - 1; i >= 0; i--) {
        wm_window_t *w = &g_windows[g_zorder[i]];
        if (w->used && w->app_type == app_type) return w;
    }
    return NULL;
}

wm_window_t *wm_create_window(app_id_t app_type, const char *title,
                              int x, int y, int w, int h, uint32_t accent,
                              win_draw_fn on_draw, win_mouse_fn on_mouse,
                              win_key_fn on_key, win_close_fn on_close,
                              void *app_data) {
    int slot = -1;
    for (int i = 0; i < WM_MAX_WINDOWS; i++) {
        if (!g_windows[i].used) { slot = i; break; }
    }
    if (slot < 0) {
        KLOG_WARN("DESKTOP", "Maximum window limit (%d) reached", WM_MAX_WINDOWS);
        return NULL;
    }

    int sw = (int)vbe_width();
    int sh = (int)vbe_height();
    if (w > sw - 20) w = sw - 20;
    if (h > sh - WM_TASKBAR_H - 16) h = sh - WM_TASKBAR_H - 16;
    if (x + w > sw - 4) x = (sw - w) / 2;
    if (y + h > sh - WM_TASKBAR_H - 4) y = 24;
    if (x < 4) x = 4;
    if (y < 4) y = 4;

    wm_window_t *win = &g_windows[slot];
    memset(win, 0, sizeof(*win));
    win->used         = true;
    win->id           = g_next_win_id++;
    win->app_type     = app_type;
    win->x            = x;
    win->y            = y;
    win->w            = w;
    win->h            = h;
    win->accent_color = accent ? accent : g_theme.accent;
    win->app_data     = app_data;
    win->on_draw      = on_draw;
    win->on_mouse     = on_mouse;
    win->on_key       = on_key;
    win->on_close     = on_close;
    strncpy(win->title, title ? title : "Window", sizeof(win->title) - 1);

    g_zorder[g_zcount++] = slot;
    KLOG_INFO("APP", "Opened window #%d: %s", win->id, win->title);
    return win;
}

void wm_close_window(wm_window_t *win) {
    int slot = find_slot_of(win);
    if (slot < 0) return;

    KLOG_INFO("APP", "Closed window #%d: %s", win->id, win->title);
    if (win->on_close) {
        win->on_close(win);
    }

    int pos = -1;
    for (int i = 0; i < g_zcount; i++) {
        if (g_zorder[i] == slot) { pos = i; break; }
    }
    if (pos >= 0) {
        for (int i = pos; i < g_zcount - 1; i++) {
            g_zorder[i] = g_zorder[i + 1];
        }
        g_zcount--;
    }

    if (g_drag_slot == slot) g_drag_slot = -1;
    memset(win, 0, sizeof(*win));
}

int wm_get_window_count(void) {
    return g_zcount;
}

const wm_window_t *wm_get_window_slot(int slot) {
    if (slot < 0 || slot >= WM_MAX_WINDOWS) return NULL;
    return &g_windows[slot];
}

static int top_visible_slot(void) {
    for (int i = g_zcount - 1; i >= 0; i--) {
        if (g_windows[g_zorder[i]].used && !g_windows[g_zorder[i]].minimized) {
            return g_zorder[i];
        }
    }
    return -1;
}

static void toggle_maximize(wm_window_t *win) {
    if (!win->maximized) {
        win->saved_x = win->x;
        win->saved_y = win->y;
        win->saved_w = win->w;
        win->saved_h = win->h;
        win->x       = 0;
        win->y       = 0;
        win->w       = (int)vbe_width();
        win->h       = (int)vbe_height() - WM_TASKBAR_H;
        win->maximized = true;
    } else {
        win->x = win->saved_x;
        win->y = win->saved_y;
        win->w = win->saved_w;
        win->h = win->saved_h;
        win->maximized = false;
    }
}

static void draw_desktop_icons(int mx, int my) {
    int count = (int)(sizeof(g_desk_icons) / sizeof(g_desk_icons[0]));
    int ix = 18;
    int iy = 18;

    for (int i = 0; i < count; i++) {
        bool hover = !g_start_open && pt_in_rect(mx, my, ix - 6, iy - 4, 76, 72);
        if (hover) {
            vbe_fill_rect_alpha(ix - 6, iy - 4, 76, 72, RGB(180, 230, 255), 55);
            vbe_draw_rect(ix - 6, iy - 4, 76, 72, g_theme.accent);
        }

        ui_draw_icon_app(ix + 14, iy + 2, g_desk_icons[i].app, 36);

        int tw = (int)strlen(g_desk_icons[i].label) * FONT_WIDTH;
        int tx = ix + 32 - tw / 2;
        vbe_draw_text(tx + 1, iy + 45, g_desk_icons[i].label, RGB(0, 0, 0));
        vbe_draw_text(tx,     iy + 44, g_desk_icons[i].label, RGB(240, 248, 255));

        iy += 82;
    }
}

static void draw_single_window(wm_window_t *win, bool focused, int mx, int my) {
    /* Soft drop shadow */
    if (!win->maximized) {
        vbe_fill_rect_alpha(win->x + 6, win->y + 6, win->w, win->h, RGB(0, 0, 0), 110);
    }

    /* Outer frame & client fill */
    uint32_t border_col = focused ? g_theme.accent : RGB(62, 76, 98);
    vbe_fill_rect(win->x, win->y, win->w, win->h, g_theme.win_bg);

    /* Titlebar */
    uint32_t tb_left  = focused ? g_theme.accent_dark : RGB(38, 46, 64);
    uint32_t tb_right = focused ? g_theme.accent      : RGB(50, 60, 82);
    vbe_fill_gradient_h(win->x, win->y, win->w, WM_TITLEBAR_H, tb_left, tb_right);
    vbe_draw_rect(win->x, win->y, win->w, win->h, border_col);

    ui_draw_icon_app(win->x + 7, win->y + 6, win->app_type, 16);
    vbe_draw_text_clipped(win->x + 28, win->y + 6, win->w - 110, win->title, RGB(255, 255, 255));

    /* Minimize, Maximize, Close buttons */
    int bx_close = win->x + win->w - 26;
    int bx_max   = bx_close - 24;
    int bx_min   = bx_max   - 24;
    int by       = win->y + 4;

    ui_button(bx_min,   by, 20, 20, "-", RGB(48, 64, 88),  RGB(240, 248, 255), mx, my, false);
    ui_button(bx_max,   by, 20, 20, "+", RGB(48, 64, 88),  RGB(240, 248, 255), mx, my, false);
    ui_button(bx_close, by, 20, 20, "X", RGB(196, 52, 66), RGB(255, 255, 255), mx, my, false);

    /* Client area */
    int cx = win->x + WM_BORDER_W;
    int cy = win->y + WM_TITLEBAR_H;
    int cw = win->w - WM_BORDER_W * 2;
    int ch = win->h - WM_TITLEBAR_H - WM_BORDER_W;

    if (win->on_draw && cw > 8 && ch > 8) {
        vbe_set_clip(cx, cy, cw, ch);
        win->on_draw(win, cx, cy, cw, ch);
        vbe_reset_clip();
    }
}

typedef struct start_entry {
    const char *title;
    const char *desc;
    app_id_t    app;
    int         action; /* 0=app, 1=emergency, 2=reboot, 3=shutdown */
} start_entry_t;

static const start_entry_t g_start_entries[] = {
    { "Notepad",        "Text & Config Editor",        APP_NOTEPAD,  0 },
    { "Paint",          "Pixel Art & GIMG Studio",     APP_PAINT,    0 },
    { "File Explorer",  "Browse GeyserFS Files",       APP_EXPLORER, 0 },
    { "Settings",       "VBE, Theme & System Info",    APP_SETTINGS, 0 },
    { "gysh Terminal",  "Geyser Command Shell",        APP_GYSH,     0 },
    { "System Log",     "Kernel & Subsystem Logs",     APP_LOG,      0 },
    { "Emergency Mode", "Switch to gysh Recovery",     APP_NONE,     1 },
    { "Reboot",         "Restart x86 Hardware",        APP_NONE,     2 },
    { "Shut Down",      "ACPI Power Off System",       APP_NONE,     3 }
};

static void draw_start_menu(int mx, int my) {
    int sh = (int)vbe_height();
    int mw = 310;
    int mh = 398;
    int mx0 = 6;
    int my0 = sh - WM_TASKBAR_H - mh - 4;

    vbe_fill_rect_alpha(mx0 + 6, my0 + 6, mw, mh, RGB(0, 0, 0), 130);
    vbe_fill_rounded_rect(mx0, my0, mw, mh, 6, RGB(18, 25, 38));
    vbe_draw_rect(mx0, my0, mw, mh, g_theme.accent);

    /* Top user/system banner */
    vbe_fill_gradient_h(mx0 + 1, my0 + 1, mw - 2, 46, g_theme.accent_dark, g_theme.accent);
    vbe_fill_circle(mx0 + 26, my0 + 24, 14, RGB(230, 248, 255));
    vbe_fill_circle(mx0 + 26, my0 + 20, 5,  g_theme.accent_dark);
    vbe_fill_rounded_rect(mx0 + 18, my0 + 27, 16, 7, 3, g_theme.accent_dark);

    vbe_draw_text(mx0 + 48, my0 + 8,  "GeyserOS v1.0", RGB(255, 255, 255));
    vbe_draw_text(mx0 + 48, my0 + 25, "root@geyser | 65 MB OS", RGB(215, 242, 255));

    int count = (int)(sizeof(g_start_entries) / sizeof(g_start_entries[0]));
    int ry = my0 + 54;

    for (int i = 0; i < count; i++) {
        if (i == 6) {
            vbe_draw_hline(mx0 + 12, ry + 2, mw - 24, RGB(54, 70, 94));
            ry += 8;
        }
        bool hover = pt_in_rect(mx, my, mx0 + 8, ry, mw - 16, 36);
        if (hover) {
            uint32_t hcol = (g_start_entries[i].action == 1) ? RGB(148, 92, 22)
                          : (g_start_entries[i].action >= 2) ? RGB(136, 38, 50)
                          : g_theme.accent_dark;
            vbe_fill_rounded_rect(mx0 + 8, ry, mw - 16, 36, 4, hcol);
        }

        if (g_start_entries[i].action == 0) {
            ui_draw_icon_app(mx0 + 16, ry + 6, g_start_entries[i].app, 24);
        } else {
            uint32_t badge = (g_start_entries[i].action == 1) ? RGB(245, 178, 52)
                           : (g_start_entries[i].action == 2) ? RGB(88, 178, 245)
                           : RGB(235, 82, 92);
            vbe_fill_rounded_rect(mx0 + 16, ry + 6, 24, 24, 5, badge);
            const char *sym = (g_start_entries[i].action == 1) ? "!" :
                              (g_start_entries[i].action == 2) ? "R" : "P";
            vbe_draw_text(mx0 + 24, ry + 10, sym, RGB(18, 22, 30));
        }

        vbe_draw_text(mx0 + 50, ry + 3,  g_start_entries[i].title, RGB(240, 246, 255));
        vbe_draw_text(mx0 + 50, ry + 19, g_start_entries[i].desc,  RGB(142, 166, 194));
        ry += 37;
    }
}

static void draw_taskbar(int mx, int my) {
    int sw = (int)vbe_width();
    int sh = (int)vbe_height();
    int ty = sh - WM_TASKBAR_H;

    vbe_fill_rect_alpha(0, ty, sw, WM_TASKBAR_H, RGB(12, 18, 30), 232);
    vbe_draw_hline(0, ty, sw, g_theme.accent);

    /* Start Button */
    uint32_t sb_col = g_start_open ? g_theme.accent : g_theme.accent_dark;
    ui_button(6, ty + 5, 98, WM_TASKBAR_H - 10, "  Geyser", sb_col, RGB(255, 255, 255), mx, my, false);
    /* Mini droplet emblem inside Start button */
    vbe_fill_circle(18, ty + 19, 6, RGB(220, 250, 255));
    vbe_fill_rect(16, ty + 11, 4, 7, RGB(120, 230, 255));

    /* Taskbar Window Buttons */
    int top_slot = top_visible_slot();
    int wx = 112;
    for (int i = 0; i < WM_MAX_WINDOWS; i++) {
        if (!g_windows[i].used) continue;
        if (wx + 132 > sw - 210) break;

        bool is_active = (i == top_slot && !g_windows[i].minimized);
        uint32_t tab_bg = is_active ? g_theme.accent_dark : RGB(30, 40, 58);
        ui_button(wx, ty + 5, 128, WM_TASKBAR_H - 10, NULL, tab_bg, RGB(240, 246, 255), mx, my, false);
        ui_draw_icon_app(wx + 6, ty + 11, g_windows[i].app_type, 16);
        vbe_draw_text_clipped(wx + 26, ty + 11, 96, g_windows[i].title,
                              g_windows[i].minimized ? RGB(155, 175, 198) : RGB(245, 250, 255));
        if (is_active) {
            vbe_fill_rect(wx + 4, ty + WM_TASKBAR_H - 6, 120, 2, g_theme.accent);
        }
        wx += 134;
    }

    /* System Tray: Log Pill + Optional FPS + RTC Clock */
    int tray_x = sw - 188;
    char log_badge[24];
    snprintf(log_badge, sizeof(log_badge), "LOG:%u", klog_count());
    ui_button(tray_x, ty + 6, 76, WM_TASKBAR_H - 12, log_badge,
              RGB(28, 42, 62), RGB(120, 218, 255), mx, my, false);

    if (g_theme.show_fps) {
        char fps_txt[20];
        snprintf(fps_txt, sizeof(fps_txt), "%u FPS", g_fps_value);
        vbe_draw_text(tray_x - 62, ty + 11, fps_txt, RGB(96, 236, 152));
    }

    rtc_time_t rt;
    rtc_read_time(&rt);
    char clk[16];
    snprintf(clk, sizeof(clk), "%02u:%02u:%02u", rt.hour, rt.minute, rt.second);
    vbe_draw_text(sw - 98, ty + 4, clk, RGB(238, 246, 255));

    char dt[16];
    snprintf(dt, sizeof(dt), "%04u-%02u-%02u", rt.year, rt.month, rt.day);
    vbe_draw_text(sw - 104, ty + 20, dt, RGB(138, 166, 196));
}

static void draw_mouse_cursor(int mx, int my) {
    if (g_theme.cursor_crosshair) {
        vbe_draw_hline(mx - 8, my, 17, RGB(0, 0, 0));
        vbe_draw_vline(mx, my - 8, 17, RGB(0, 0, 0));
        vbe_draw_hline(mx - 7, my, 15, RGB(70, 240, 255));
        vbe_draw_vline(mx, my - 7, 15, RGB(70, 240, 255));
        return;
    }
    for (int r = 0; r < 18; r++) {
        for (int c = 0; c < 12; c++) {
            uint8_t p = g_cursor_bmp[r][c];
            if (p == 1) vbe_put_pixel(mx + c, my + r, RGB(10, 14, 20));
            else if (p == 2) vbe_put_pixel(mx + c, my + r, RGB(250, 252, 255));
        }
    }
}

static void handle_mouse(const mouse_state_t *ms) {
    int sw = (int)vbe_width();
    int sh = (int)vbe_height();
    int ty = sh - WM_TASKBAR_H;

    /* 1. Active window dragging */
    if (g_drag_slot >= 0) {
        if (ms->left_down && g_windows[g_drag_slot].used) {
            wm_window_t *w = &g_windows[g_drag_slot];
            w->x = ms->x - g_drag_off_x;
            w->y = ms->y - g_drag_off_y;
            if (w->y < 0) w->y = 0;
            if (w->y > ty - WM_TITLEBAR_H) w->y = ty - WM_TITLEBAR_H;
            if (w->x < -w->w + 64) w->x = -w->w + 64;
            if (w->x > sw - 64) w->x = sw - 64;
            return;
        }
        g_drag_slot = -1;
    }

    /* 2. Start Menu click handling when open */
    if (g_start_open && ms->left_pressed) {
        int mw = 310, mh = 398;
        int mx0 = 6, my0 = ty - mh - 4;

        if (pt_in_rect(ms->x, ms->y, 6, ty + 5, 98, WM_TASKBAR_H - 10)) {
            g_start_open = false;
            return;
        }
        if (pt_in_rect(ms->x, ms->y, mx0, my0, mw, mh)) {
            int count = (int)(sizeof(g_start_entries) / sizeof(g_start_entries[0]));
            int ry = my0 + 54;
            for (int i = 0; i < count; i++) {
                if (i == 6) ry += 8;
                if (pt_in_rect(ms->x, ms->y, mx0 + 8, ry, mw - 16, 36)) {
                    g_start_open = false;
                    if (g_start_entries[i].action == 0) {
                        app_launch_by_id(g_start_entries[i].app);
                    } else if (g_start_entries[i].action == 1) {
                        g_req_emergency = true;
                    } else if (g_start_entries[i].action == 2) {
                        cpu_reboot();
                    } else if (g_start_entries[i].action == 3) {
                        cpu_shutdown();
                    }
                    return;
                }
                ry += 37;
            }
            return;
        }
        g_start_open = false;
    }

    /* 3. Taskbar click handling */
    if (ms->left_pressed && ms->y >= ty) {
        if (pt_in_rect(ms->x, ms->y, 6, ty + 5, 98, WM_TASKBAR_H - 10)) {
            g_start_open = !g_start_open;
            return;
        }
        if (pt_in_rect(ms->x, ms->y, sw - 188, ty + 6, 76, WM_TASKBAR_H - 12)) {
            app_log_open();
            return;
        }

        int top_slot = top_visible_slot();
        int wx = 112;
        for (int i = 0; i < WM_MAX_WINDOWS; i++) {
            if (!g_windows[i].used) continue;
            if (wx + 132 > sw - 210) break;
            if (pt_in_rect(ms->x, ms->y, wx, ty + 5, 128, WM_TASKBAR_H - 10)) {
                if (i == top_slot && !g_windows[i].minimized) {
                    g_windows[i].minimized = true;
                } else {
                    wm_focus_window(&g_windows[i]);
                }
                return;
            }
            wx += 134;
        }
        return;
    }

    /* 4. Window hit-testing top -> bottom */
    for (int z = g_zcount - 1; z >= 0; z--) {
        int slot = g_zorder[z];
        wm_window_t *win = &g_windows[slot];
        if (!win->used || win->minimized) continue;

        if (pt_in_rect(ms->x, ms->y, win->x, win->y, win->w, win->h)) {
            if (ms->left_pressed || ms->right_pressed) {
                wm_focus_window(win);
            }

            /* Titlebar buttons & drag */
            if (ms->y < win->y + WM_TITLEBAR_H) {
                if (ms->left_pressed) {
                    int bx_close = win->x + win->w - 26;
                    int bx_max   = bx_close - 24;
                    int bx_min   = bx_max   - 24;
                    int by       = win->y + 4;

                    if (pt_in_rect(ms->x, ms->y, bx_close, by, 20, 20)) {
                        wm_close_window(win);
                        return;
                    }
                    if (pt_in_rect(ms->x, ms->y, bx_max, by, 20, 20)) {
                        toggle_maximize(win);
                        return;
                    }
                    if (pt_in_rect(ms->x, ms->y, bx_min, by, 20, 20)) {
                        win->minimized = true;
                        return;
                    }
                    if (!win->maximized) {
                        g_drag_slot  = find_slot_of(win);
                        g_drag_off_x = ms->x - win->x;
                        g_drag_off_y = ms->y - win->y;
                    }
                }
                return;
            }

            /* Client area mouse event */
            if (win->on_mouse) {
                int cx = win->x + WM_BORDER_W;
                int cy = win->y + WM_TITLEBAR_H;
                int cw = win->w - WM_BORDER_W * 2;
                int ch = win->h - WM_TITLEBAR_H - WM_BORDER_W;
                win->on_mouse(win, ms->x - cx, ms->y - cy, cw, ch, ms);
            }
            return;
        }
    }

    /* 5. Desktop Icons click handling */
    if (ms->left_pressed) {
        int count = (int)(sizeof(g_desk_icons) / sizeof(g_desk_icons[0]));
        int ix = 18, iy = 18;
        for (int i = 0; i < count; i++) {
            if (pt_in_rect(ms->x, ms->y, ix - 6, iy - 4, 76, 72)) {
                app_launch_by_id(g_desk_icons[i].app);
                return;
            }
            iy += 82;
        }
    }
}

void app_launch_by_id(app_id_t id) {
    switch (id) {
        case APP_NOTEPAD:  app_notepad_open(NULL);  break;
        case APP_PAINT:    app_paint_open(NULL);    break;
        case APP_EXPLORER: app_explorer_open(NULL); break;
        case APP_SETTINGS: app_settings_open();     break;
        case APP_GYSH:     app_terminal_open();     break;
        case APP_LOG:      app_log_open();          break;
        default: break;
    }
}

void wm_run_desktop(void) {
    /* Open a welcoming Notepad or Terminal on first launch if no windows exist */
    if (g_zcount == 0) {
        app_notepad_open("/docs/welcome.txt");
    }

    g_fps_last_sec = timer_get_seconds();
    g_fps_frames   = 0;

    for (;;) {
        uint32_t frame_start = timer_get_ticks();

        /* Keyboard input & global desktop hotkeys */
        key_event_t ev;
        while (keyboard_poll(&ev)) {
            if (ev.pressed) {
                if (ev.key == KEY_SUPER || (ev.alt && (ev.key == 's' || ev.key == 'S'))) {
                    g_start_open = !g_start_open;
                    continue;
                }
                if (ev.key == KEY_F12 || (ev.ctrl && ev.alt && (ev.key == 'e' || ev.key == 'E'))) {
                    g_req_emergency = true;
                    continue;
                }
                if (ev.ctrl && ev.alt && (ev.key == 't' || ev.key == 'T')) {
                    g_start_open = false;
                    app_terminal_open();
                    continue;
                }
                if (ev.key == 27 && g_start_open) {
                    g_start_open = false;
                    continue;
                }
            }

            int top_slot = top_visible_slot();
            if (top_slot >= 0 && g_windows[top_slot].on_key) {
                g_windows[top_slot].on_key(&g_windows[top_slot], &ev);
            }
        }

        /* Mouse input */
        mouse_state_t ms;
        mouse_poll_frame(&ms);
        g_live_mx = ms.x;
        g_live_my = ms.y;
        handle_mouse(&ms);

        /* Check if Emergency Mode was requested via Start Menu, Settings, gysh, or Hotkey */
        if (g_req_emergency) {
            g_req_emergency = false;
            g_start_open    = false;
            emergency_enter(EMERG_USER_REQUEST,
                            "Entered from GeyserOS Desktop (type 'gui' to resume)",
                            NULL, false);
            g_wp_cached_w = 0; /* Refresh desktop cleanly after returning */
            continue;
        }

        /* Rebuild cached wallpaper if resolution or style changed */
        uint32_t sw = vbe_width();
        uint32_t sh = vbe_height();
        if (g_wp_cached_w != sw || g_wp_cached_h != sh || g_wp_cached_style != g_theme.wallpaper) {
            rebuild_wallpaper_cache();
        }

        /* Composite Frame */
        vbe_reset_clip();
        if (g_wallpaper_cache && sw * sh <= MAX_WALLPAPER_PIXELS) {
            const vbe_info_state_t *vi = vbe_get_info();
            memcpy(vi->backbuffer, g_wallpaper_cache, sw * sh * sizeof(uint32_t));
        } else {
            vbe_clear(RGB(12, 32, 58));
        }

        draw_desktop_icons(ms.x, ms.y);

        int top_slot = top_visible_slot();
        for (int z = 0; z < g_zcount; z++) {
            int slot = g_zorder[z];
            if (g_windows[slot].used && !g_windows[slot].minimized) {
                draw_single_window(&g_windows[slot], slot == top_slot, ms.x, ms.y);
            }
        }

        draw_taskbar(ms.x, ms.y);
        if (g_start_open) {
            draw_start_menu(ms.x, ms.y);
        }

        draw_mouse_cursor(ms.x, ms.y);
        vbe_swap_buffers();

        /* FPS accounting & ~60 Hz frame pacing */
        g_fps_frames++;
        uint32_t now_sec = timer_get_seconds();
        if (now_sec != g_fps_last_sec) {
            g_fps_value    = g_fps_frames;
            g_fps_frames   = 0;
            g_fps_last_sec = now_sec;
        }

        uint32_t elapsed = timer_get_ticks() - frame_start;
        if (elapsed < 16U) {
            timer_sleep_ms(16U - elapsed);
        }
    }
}
