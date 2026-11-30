#ifndef GEYSEROS_WM_H
#define GEYSEROS_WM_H

#include <stdbool.h>
#include <stdint.h>
#include <keyboard.h>
#include <mouse.h>

#define WM_MAX_WINDOWS   12
#define WM_TITLEBAR_H    28
#define WM_TASKBAR_H     38
#define WM_BORDER_W      2

typedef enum app_id {
    APP_NONE     = 0,
    APP_NOTEPAD  = 1,
    APP_PAINT    = 2,
    APP_EXPLORER = 3,
    APP_SETTINGS = 4,
    APP_GYSH     = 5,
    APP_LOG      = 6
} app_id_t;

typedef enum wallpaper_style {
    WALLPAPER_GEYSER_OCEAN  = 0,
    WALLPAPER_OBSIDIAN      = 1,
    WALLPAPER_SUNSET_THERM  = 2,
    WALLPAPER_ALPINE_MIST   = 3,
    WALLPAPER_CLASSIC_TEAL  = 4
} wallpaper_style_t;

typedef struct desktop_theme {
    wallpaper_style_t wallpaper;
    uint32_t          accent;
    uint32_t          accent_dark;
    uint32_t          win_bg;
    uint32_t          panel_bg;
    uint32_t          text_primary;
    uint32_t          text_muted;
    bool              show_fps;
    bool              cursor_crosshair;
} desktop_theme_t;

struct wm_window;

typedef void (*win_draw_fn)(struct wm_window *win, int cx, int cy, int cw, int ch);
typedef void (*win_mouse_fn)(struct wm_window *win, int lx, int ly, int cw, int ch, const mouse_state_t *ms);
typedef void (*win_key_fn)(struct wm_window *win, const key_event_t *ev);
typedef void (*win_close_fn)(struct wm_window *win);

typedef struct wm_window {
    bool         used;
    bool         minimized;
    bool         maximized;
    int          id;
    app_id_t     app_type;
    char         title[64];
    int          x, y, w, h;
    int          saved_x, saved_y, saved_w, saved_h;
    uint32_t     accent_color;
    void        *app_data;
    win_draw_fn  on_draw;
    win_mouse_fn on_mouse;
    win_key_fn   on_key;
    win_close_fn on_close;
} wm_window_t;

void             wm_init(void);
void             wm_run_desktop(void);
void             wm_handle_resolution_change(void);

wm_window_t     *wm_create_window(app_id_t app_type, const char *title,
                                  int x, int y, int w, int h, uint32_t accent,
                                  win_draw_fn on_draw, win_mouse_fn on_mouse,
                                  win_key_fn on_key, win_close_fn on_close,
                                  void *app_data);
void             wm_close_window(wm_window_t *win);
void             wm_focus_window(wm_window_t *win);
wm_window_t     *wm_find_by_app(app_id_t app_type);
int              wm_get_window_count(void);
const wm_window_t *wm_get_window_slot(int slot);

desktop_theme_t *wm_get_theme(void);
void             wm_set_accent_preset(int preset);
void             wm_request_emergency(void);
uint32_t         wm_get_fps(void);

/* Shared UI widget helper primitives for apps */
bool ui_button(int x, int y, int w, int h, const char *label, uint32_t bg, uint32_t fg,
               int mx, int my, bool clicked);
void ui_draw_icon_app(int x, int y, app_id_t app, int size);

#endif /* GEYSEROS_WM_H */
