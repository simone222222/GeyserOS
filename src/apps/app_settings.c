#include <apps.h>
#include <vbe.h>
#include <mouse.h>
#include <memory.h>
#include <timer.h>
#include <cpu.h>
#include <pci.h>
#include <fs.h>
#include <log.h>
#include <serial.h>
#include <string.h>

typedef struct settings_state {
    int  tab; /* 0=Appearance, 1=Display(VBE), 2=System(65MB), 3=Recovery/Log */
    char status[72];
} settings_state_t;

static const char *const g_tabs[4] = {
    "Appearance",
    "VBE Display",
    "System Info",
    "Recovery/Log"
};

static const char *const g_wp_names[5] = {
    "Geyser Ocean",
    "Obsidian Night",
    "Thermal Sunset",
    "Alpine Mist",
    "Classic Teal"
};

static const char *const g_accent_names[5] = {
    "Cyan", "Emerald", "Amber", "Violet", "Crimson"
};

static void settings_draw(wm_window_t *win, int cx, int cy, int cw, int ch) {
    settings_state_t *st = (settings_state_t *)win->app_data;
    if (!st) return;

    desktop_theme_t *th = wm_get_theme();
    int side_w = 132;
    int body_h = ch - 24;

    /* Left Category Sidebar */
    vbe_fill_rect(cx, cy, side_w, body_h, RGB(20, 27, 40));
    vbe_draw_vline(cx + side_w, cy, body_h, RGB(46, 62, 86));
    vbe_draw_text(cx + 12, cy + 12, "SETTINGS", RGB(126, 158, 194));

    for (int i = 0; i < 4; i++) {
        uint32_t bg = (st->tab == i) ? th->accent_dark : RGB(28, 38, 56);
        ui_button(cx + 8, cy + 36 + i * 34, side_w - 16, 28,
                  g_tabs[i], bg, RGB(240, 248, 255), -1, -1, false);
    }

    /* Right Panel */
    int px = cx + side_w + 16;
    int pw = cw - side_w - 28;
    vbe_fill_rect(cx + side_w + 1, cy, cw - side_w - 1, body_h, RGB(15, 20, 30));

    if (st->tab == 0) {
        vbe_draw_text(px, cy + 14, "Desktop Wallpaper Style", RGB(120, 214, 255));
        for (int i = 0; i < 5; i++) {
            int bx = px + (i % 2) * 184;
            int by = cy + 38 + (i / 2) * 32;
            uint32_t bg = ((int)th->wallpaper == i) ? th->accent_dark : RGB(34, 46, 66);
            ui_button(bx, by, 174, 26, g_wp_names[i], bg, RGB(240, 248, 255), -1, -1, false);
        }

        vbe_draw_text(px, cy + 146, "Window Accent Theme", RGB(120, 214, 255));
        for (int i = 0; i < 5; i++) {
            ui_button(px + i * 74, cy + 170, 68, 26, g_accent_names[i],
                      RGB(38, 50, 72), RGB(240, 248, 255), -1, -1, false);
        }

        vbe_draw_text(px, cy + 212, "Mouse Pointer & Speed", RGB(120, 214, 255));
        ui_button(px, cy + 236, 174, 26,
                  th->cursor_crosshair ? "Cursor: Crosshair" : "Cursor: Arrow",
                  RGB(38, 52, 74), RGB(240, 248, 255), -1, -1, false);

        char spd_lbl[32];
        snprintf(spd_lbl, sizeof(spd_lbl), "Mouse Speed: %dx", mouse_get_speed());
        ui_button(px + 184, cy + 236, 174, 26, spd_lbl,
                  RGB(38, 52, 74), RGB(240, 248, 255), -1, -1, false);
    }
    else if (st->tab == 1) {
        const vbe_info_state_t *vi = vbe_get_info();
        vbe_draw_text(px, cy + 14, "VESA VBE / Linear Framebuffer Configuration", RGB(120, 214, 255));

        char l1[96], l2[96], l3[96];
        snprintf(l1, sizeof(l1), "Active Driver : %s", vi->driver_name);
        snprintf(l2, sizeof(l2), "Resolution    : %u x %u @ %u BPP (Pitch %u B)",
                 vi->width, vi->height, vi->bpp, vi->pitch);
        snprintf(l3, sizeof(l3), "Physical VRAM : 0x%08X   |   BGA Mode-Switch: %s",
                 vi->phys_addr, vi->bga_supported ? "Available" : "Boot-Locked");

        vbe_draw_text_clipped(px, cy + 44, pw, l1, RGB(228, 238, 250));
        vbe_draw_text_clipped(px, cy + 66, pw, l2, RGB(228, 238, 250));
        vbe_draw_text_clipped(px, cy + 88, pw, l3, RGB(176, 202, 228));

        vbe_draw_text(px, cy + 126, "Runtime Resolution Switch (QEMU/Bochs/VBox BGA)", RGB(120, 214, 255));
        ui_button(px,       cy + 150, 112, 28, "800x600",  RGB(38, 54, 78), RGB(245,250,255), -1, -1, false);
        ui_button(px + 122, cy + 150, 112, 28, "1024x768", RGB(38, 54, 78), RGB(245,250,255), -1, -1, false);
        ui_button(px + 244, cy + 150, 112, 28, "1280x720", RGB(38, 54, 78), RGB(245,250,255), -1, -1, false);

        vbe_draw_text(px, cy + 198, "Compositor Diagnostics", RGB(120, 214, 255));
        ui_button(px, cy + 222, 210, 28,
                  th->show_fps ? "Taskbar FPS Badge: ON" : "Taskbar FPS Badge: OFF",
                  th->show_fps ? RGB(32, 124, 90) : RGB(38, 54, 78), RGB(255,255,255), -1, -1, false);
    }
    else if (st->tab == 2) {
        const cpu_info_t *c = cpu_get_info();
        mem_stats_t ms;
        memory_get_stats(&ms);

        vbe_draw_text(px, cy + 14, "GeyserOS v1.0  -  65 MB System Profile", RGB(120, 214, 255));

        char c1[96], c2[96], c3[96], c4[96];
        snprintf(c1, sizeof(c1), "Processor    : %s", c->brand);
        snprintf(c2, sizeof(c2), "CPU Vendor   : %s (Fam %u Mod %u)%s%s",
                 c->vendor, c->family, c->model,
                 c->has_fpu ? " [FPU]" : "", c->has_sse2 ? " [SSE2]" : "");
        snprintf(c3, sizeof(c3), "Physical RAM : %u MB Detected  |  PCI Devices: %u",
                 ms.total_ram_kb / 1024U, pci_get_device_count());
        uint32_t up = timer_get_seconds();
        snprintf(c4, sizeof(c4), "Uptime       : %uh %um %us  |  GeyserFS: %u files/dirs (%u B)",
                 up / 3600U, (up / 60U) % 60U, up % 60U, fs_used_nodes(), fs_total_bytes());

        vbe_draw_text_clipped(px, cy + 44,  pw, c1, RGB(230, 240, 252));
        vbe_draw_text_clipped(px, cy + 66,  pw, c2, RGB(184, 206, 230));
        vbe_draw_text_clipped(px, cy + 88,  pw, c3, RGB(230, 240, 252));
        vbe_draw_text_clipped(px, cy + 110, pw, c4, RGB(184, 206, 230));

        vbe_draw_text(px, cy + 148, "Kernel Heap Memory Usage", RGB(120, 214, 255));
        int bar_w = (pw > 340) ? 340 : (pw - 10);
        vbe_fill_rounded_rect(px, cy + 172, bar_w, 18, 4, RGB(26, 36, 52));
        uint32_t pct = (ms.heap_total_bytes > 0)
            ? ((ms.heap_used_bytes * 100U) / ms.heap_total_bytes) : 0;
        int fill = (int)((bar_w * pct) / 100U);
        if (fill < 6) fill = 6;
        vbe_fill_rounded_rect(px, cy + 172, fill, 18, 4, th->accent);

        char htxt[96];
        snprintf(htxt, sizeof(htxt), "%u KB used / %u KB total heap (%u%%, %u active allocs)",
                 ms.heap_used_bytes / 1024U, ms.heap_total_bytes / 1024U, pct, ms.alloc_blocks);
        vbe_draw_text_clipped(px, cy + 198, pw, htxt, RGB(185, 210, 234));
    }
    else if (st->tab == 3) {
        vbe_draw_text(px, cy + 14, "Kernel Logging & COM1 Telemetry", RGB(120, 214, 255));

        log_level_t cur_lvl = klog_get_min_level();
        ui_button(px,       cy + 40, 82, 26, "DEBUG+", (cur_lvl == LOG_DEBUG) ? th->accent_dark : RGB(36,48,70), RGB(255,255,255), -1,-1,false);
        ui_button(px + 90,  cy + 40, 82, 26, "INFO+",  (cur_lvl == LOG_INFO)  ? th->accent_dark : RGB(36,48,70), RGB(255,255,255), -1,-1,false);
        ui_button(px + 180, cy + 40, 82, 26, "WARN+",  (cur_lvl == LOG_WARN)  ? th->accent_dark : RGB(36,48,70), RGB(255,255,255), -1,-1,false);
        ui_button(px + 270, cy + 40, 82, 26, "ERROR+", (cur_lvl == LOG_ERROR) ? th->accent_dark : RGB(36,48,70), RGB(255,255,255), -1,-1,false);

        ui_button(px, cy + 78, 200, 26,
                  serial_get_enabled() ? "COM1 Serial Mirror: ON" : "COM1 Serial Mirror: OFF",
                  serial_get_enabled() ? RGB(30, 118, 88) : RGB(52, 62, 80), RGB(255,255,255), -1,-1,false);
        ui_button(px + 210, cy + 78, 142, 26, "Open Log App", RGB(40, 78, 132), RGB(255,255,255), -1,-1,false);

        ui_button(px,       cy + 114, 170, 26, "Emit Test Log",     RGB(44, 60, 86), RGB(240,248,255), -1,-1,false);
        ui_button(px + 182, cy + 114, 170, 26, "Sync kernel.log",   RGB(44, 60, 86), RGB(240,248,255), -1,-1,false);

        vbe_draw_text(px, cy + 160, "GeyserOS Emergency Recovery Mode", RGB(255, 198, 78));
        vbe_draw_text_clipped(px, cy + 182, pw,
                              "Switches into full-screen diagnostic console with gysh.",
                              RGB(172, 192, 214));
        vbe_draw_text_clipped(px, cy + 200, pw,
                              "Type 'gui' inside Emergency Mode to return to Desktop!",
                              RGB(142, 166, 192));
        ui_button(px, cy + 226, 240, 32, "Enter Emergency Mode Now",
                  RGB(172, 98, 22), RGB(255, 250, 235), -1, -1, false);
    }

    /* Status Footer */
    int sy = cy + ch - 24;
    vbe_fill_rect(cx, sy, cw, 24, RGB(24, 32, 46));
    vbe_draw_hline(cx, sy, cw, RGB(48, 64, 88));
    vbe_draw_text_clipped(cx + 10, sy + 4, cw - 20, st->status, RGB(168, 196, 224));
}

static void settings_mouse(wm_window_t *win, int lx, int ly, int cw, int ch, const mouse_state_t *ms) {
    (void)cw; (void)ch;
    settings_state_t *st = (settings_state_t *)win->app_data;
    if (!st || !ms->left_pressed) return;

    desktop_theme_t *th = wm_get_theme();
    int side_w = 132;

    /* Category tabs */
    if (lx >= 8 && lx < side_w - 8 && ly >= 36 && ly < 36 + 4 * 34) {
        int t = (ly - 36) / 34;
        if (t >= 0 && t < 4) st->tab = t;
        return;
    }

    int px = side_w + 16;

    if (st->tab == 0) {
        for (int i = 0; i < 5; i++) {
            int bx = px + (i % 2) * 184;
            int by = 38 + (i / 2) * 32;
            if (lx >= bx && lx < bx + 174 && ly >= by && ly < by + 26) {
                th->wallpaper = (wallpaper_style_t)i;
                snprintf(st->status, sizeof(st->status), "Wallpaper set to %s", g_wp_names[i]);
                KLOG_INFO("SETTINGS", "Changed wallpaper to %s", g_wp_names[i]);
                return;
            }
        }
        for (int i = 0; i < 5; i++) {
            int bx = px + i * 74;
            if (lx >= bx && lx < bx + 68 && ly >= 170 && ly < 196) {
                wm_set_accent_preset(i);
                snprintf(st->status, sizeof(st->status), "Accent theme set to %s", g_accent_names[i]);
                return;
            }
        }
        if (lx >= px && lx < px + 174 && ly >= 236 && ly < 262) {
            th->cursor_crosshair = !th->cursor_crosshair;
            return;
        }
        if (lx >= px + 184 && lx < px + 358 && ly >= 236 && ly < 262) {
            int ns = (mouse_get_speed() % 3) + 1;
            mouse_set_speed(ns);
            snprintf(st->status, sizeof(st->status), "Mouse speed set to %dx", ns);
            return;
        }
    }
    else if (st->tab == 1) {
        if (ly >= 150 && ly < 178) {
            uint32_t rw = 0, rh = 0;
            if (lx >= px && lx < px + 112)             { rw = 800;  rh = 600; }
            else if (lx >= px + 122 && lx < px + 234)  { rw = 1024; rh = 768; }
            else if (lx >= px + 244 && lx < px + 356)  { rw = 1280; rh = 720; }
            if (rw != 0) {
                if (vbe_set_mode_bga(rw, rh)) {
                    wm_handle_resolution_change();
                    snprintf(st->status, sizeof(st->status), "Switched VBE mode to %ux%u", rw, rh);
                } else {
                    strcpy(st->status, "BGA runtime switch unavailable on this VBE adapter");
                }
                return;
            }
        }
        if (lx >= px && lx < px + 210 && ly >= 222 && ly < 250) {
            th->show_fps = !th->show_fps;
            return;
        }
    }
    else if (st->tab == 3) {
        if (ly >= 40 && ly < 66) {
            if (lx >= px && lx < px + 82)             klog_set_min_level(LOG_DEBUG);
            else if (lx >= px + 90 && lx < px + 172)  klog_set_min_level(LOG_INFO);
            else if (lx >= px + 180 && lx < px + 262) klog_set_min_level(LOG_WARN);
            else if (lx >= px + 270 && lx < px + 352) klog_set_min_level(LOG_ERROR);
            return;
        }
        if (lx >= px && lx < px + 200 && ly >= 78 && ly < 104) {
            serial_set_enabled(!serial_get_enabled());
            return;
        }
        if (lx >= px + 210 && lx < px + 352 && ly >= 78 && ly < 104) {
            app_log_open();
            return;
        }
        if (lx >= px && lx < px + 170 && ly >= 114 && ly < 140) {
            KLOG_INFO("DIAG", "Diagnostic test entry emitted from Settings");
            strcpy(st->status, "Logged test entry to Kernel Log");
            return;
        }
        if (lx >= px + 182 && lx < px + 352 && ly >= 114 && ly < 140) {
            klog_sync_to_fs();
            strcpy(st->status, "Exported logs to /logs/kernel.log");
            return;
        }
        if (lx >= px && lx < px + 240 && ly >= 226 && ly < 258) {
            wm_request_emergency();
            return;
        }
    }
}

static void settings_close(wm_window_t *win) {
    if (win->app_data) {
        kfree(win->app_data);
        win->app_data = NULL;
    }
}

wm_window_t *app_settings_open(void) {
    wm_window_t *existing = wm_find_by_app(APP_SETTINGS);
    if (existing) {
        wm_focus_window(existing);
        return existing;
    }

    settings_state_t *st = (settings_state_t *)kzalloc(sizeof(settings_state_t));
    if (!st) return NULL;
    strcpy(st->status, "Configure GeyserOS appearance, VBE display, and recovery");

    return wm_create_window(APP_SETTINGS, "Settings",
                            190, 82, 526, 336, RGB(64, 158, 198),
                            settings_draw, settings_mouse, NULL, settings_close, st);
}
