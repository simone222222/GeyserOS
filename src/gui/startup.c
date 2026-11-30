#include <startup.h>
#include <vbe.h>
#include <timer.h>
#include <keyboard.h>
#include <log.h>
#include <string.h>
#include <memory.h>
#include <pci.h>
#include <fs.h>

typedef struct boot_stage {
    const char *label;
    int         pct;
} boot_stage_t;

static const boot_stage_t g_stages[] = {
    { "Verifying GDT, 256-entry IDT & 8259 PIC...",       14 },
    { "Calibrating 1000 Hz PIT & CMOS Real-Time Clock...", 28 },
    { "Checking 65 MB Memory Profile & Kernel Heap...",   44 },
    { "Binding VESA VBE Linear Framebuffer...",           60 },
    { "Starting PS/2 Keyboard & Mouse Input Drivers...",  74 },
    { "Mounting GeyserFS & Synchronizing Kernel Log...",  88 },
    { "Initializing gysh & GeyserOS Desktop Shell...",   100 }
};

static void draw_geyser_emblem(int cx, int cy, int frame) {
    /* Outer glowing ring */
    vbe_fill_circle(cx, cy, 46, RGB(12, 36, 62));
    vbe_draw_circle(cx, cy, 46, RGB(36, 130, 190));
    vbe_draw_circle(cx, cy, 45, RGB(24, 96, 150));

    /* Geothermal basin base */
    vbe_fill_rounded_rect(cx - 28, cy + 18, 56, 10, 4, RGB(50, 72, 96));
    vbe_fill_rounded_rect(cx - 20, cy + 14, 40, 6,  3, RGB(78, 112, 145));

    /* Central erupting water column */
    int pulse = (frame % 12) - 6;
    if (pulse < 0) pulse = -pulse;
    int top_y = cy - 26 - pulse;

    vbe_fill_rect(cx - 5, top_y + 8, 10, (cy + 14) - (top_y + 8), RGB(48, 196, 245));
    vbe_fill_rect(cx - 2, top_y + 4, 4,  (cy + 14) - (top_y + 4), RGB(215, 250, 255));

    /* Crown spray arcs & animated droplets */
    vbe_fill_circle(cx, top_y + 6, 8, RGB(120, 232, 255));
    vbe_fill_circle(cx - 12, top_y + 12, 6, RGB(56, 198, 246));
    vbe_fill_circle(cx + 12, top_y + 12, 6, RGB(56, 198, 246));

    int drop_off = (frame * 2) % 14;
    vbe_fill_circle(cx - 18 - drop_off / 3, top_y + 8 + drop_off, 3, RGB(165, 240, 255));
    vbe_fill_circle(cx + 18 + drop_off / 3, top_y + 8 + drop_off, 3, RGB(165, 240, 255));
    vbe_fill_circle(cx, top_y - 4 - drop_off / 3, 3, RGB(230, 252, 255));
}

bool startup_run(bool force_emergency) {
    if (!vbe_is_available()) {
        return true;
    }

    KLOG_INFO("STARTUP", "Running GeyserOS graphical startup sequence");
    vbe_reset_clip();

    bool want_emergency = force_emergency;
    bool skip_anim      = false;
    int  num_stages     = (int)(sizeof(g_stages) / sizeof(g_stages[0]));
    int  sw             = (int)vbe_width();
    int  sh             = (int)vbe_height();

    for (int s = 0; s < num_stages; s++) {
        int prev_pct = (s == 0) ? 0 : g_stages[s - 1].pct;
        int targ_pct = g_stages[s].pct;

        for (int pct = prev_pct; pct <= targ_pct; pct += 4) {
            key_event_t ev;
            while (keyboard_poll(&ev)) {
                if (ev.pressed) {
                    if (ev.key == KEY_F8 || ev.key == 'e' || ev.key == 'E') {
                        want_emergency = true;
                        KLOG_WARN("STARTUP", "Emergency Mode requested by user during startup");
                    } else if (ev.key == ' ' || ev.key == '\n' || ev.key == 27) {
                        skip_anim = true;
                    }
                }
            }

            /* Background gradient */
            vbe_fill_gradient_v(0, 0, sw, sh, RGB(7, 15, 28), RGB(14, 34, 58));

            /* Subtle top/bottom accent bars */
            vbe_fill_rect(0, 0, sw, 3, want_emergency ? RGB(245, 166, 35) : RGB(45, 198, 245));
            vbe_fill_rect(0, sh - 3, sw, 3, want_emergency ? RGB(245, 166, 35) : RGB(45, 198, 245));

            int cx = sw / 2;
            int cy = sh / 2 - 90;

            draw_geyser_emblem(cx, cy, pct / 2);

            /* Title & Subtitle */
            const char *title = "GeyserOS";
            int title_w = (int)strlen(title) * FONT_WIDTH * 3;
            vbe_draw_text_scaled(cx - title_w / 2, cy + 64, title, RGB(235, 248, 255), 3);

            const char *sub = "v1.0  |  65 MB Protected-Mode C Operating System";
            vbe_draw_text(cx - ((int)strlen(sub) * FONT_WIDTH) / 2, cy + 118, sub, RGB(130, 182, 218));

            /* Progress Bar */
            int bar_w = 440;
            int bar_h = 16;
            int bar_x = cx - bar_w / 2;
            int bar_y = cy + 158;

            vbe_fill_rounded_rect(bar_x - 2, bar_y - 2, bar_w + 4, bar_h + 4, 6, RGB(28, 56, 86));
            vbe_fill_rounded_rect(bar_x, bar_y, bar_w, bar_h, 5, RGB(10, 22, 38));

            int fill_w = (bar_w * pct) / 100;
            if (fill_w > 4) {
                uint32_t bar_col = want_emergency ? RGB(245, 170, 50) : RGB(46, 204, 248);
                vbe_fill_rounded_rect(bar_x, bar_y, fill_w, bar_h, 5, bar_col);
            }

            /* Stage label & Percentage */
            char status_line[96];
            snprintf(status_line, sizeof(status_line), "%s (%d%%)", g_stages[s].label, pct);
            vbe_draw_text(cx - ((int)strlen(status_line) * FONT_WIDTH) / 2,
                          bar_y + 26, status_line, RGB(195, 222, 242));

            /* Mini Live Kernel Log Tail Box */
            int box_w = 560;
            int box_h = 92;
            int box_x = cx - box_w / 2;
            int box_y = bar_y + 58;
            vbe_fill_rounded_rect(box_x, box_y, box_w, box_h, 6, RGB(8, 18, 32));
            vbe_draw_rect(box_x, box_y, box_w, box_h, RGB(26, 58, 88));

            uint32_t lcnt = klog_count();
            uint32_t show = (lcnt > 4U) ? 4U : lcnt;
            for (uint32_t i = 0; i < show; i++) {
                klog_entry_t e;
                if (klog_get_entry(lcnt - show + i, &e)) {
                    char lbuf[96];
                    snprintf(lbuf, sizeof(lbuf), "[%s] %-7s %s",
                             klog_level_name(e.level), e.tag, e.msg);
                    vbe_draw_text_clipped(box_x + 10, box_y + 10 + (int)i * 18,
                                          box_w - 20, lbuf, klog_level_color(e.level));
                }
            }

            /* Footer Hint */
            if (want_emergency) {
                const char *em = "[!] EMERGENCY RECOVERY MODE SELECTED - LOADING GYSH CONSOLE...";
                vbe_draw_text(cx - ((int)strlen(em) * FONT_WIDTH) / 2,
                              sh - 36, em, RGB(255, 196, 70));
            } else {
                const char *hint = "Press [F8] or [E] for Emergency Mode   |   [SPACE] Fast Boot";
                vbe_draw_text(cx - ((int)strlen(hint) * FONT_WIDTH) / 2,
                              sh - 36, hint, RGB(115, 152, 184));
            }

            vbe_swap_buffers();

            if (!skip_anim) {
                timer_sleep_ms(22);
            }
        }
    }

    klog_sync_to_fs();
    if (!skip_anim) {
        timer_sleep_ms(140);
    }
    keyboard_flush();
    return want_emergency;
}
