#include <emergency.h>
#include <vbe.h>
#include <vga_text.h>
#include <keyboard.h>
#include <timer.h>
#include <memory.h>
#include <fs.h>
#include <log.h>
#include <gysh.h>
#include <io.h>
#include <string.h>

#define EM_MAX_LINES 28
#define EM_LINE_COLS 120

typedef struct emerg_term {
    char         lines[EM_MAX_LINES][EM_LINE_COLS];
    gysh_color_t colors[EM_MAX_LINES];
    int          line_count;
    int          cur_col;
} emerg_term_t;

static emerg_term_t g_eterm;

static uint32_t emerg_vbe_color(gysh_color_t col) {
    switch (col) {
        case GYSH_COL_PROMPT:  return RGB(255, 196, 77);
        case GYSH_COL_ACCENT:  return RGB(92,  214, 255);
        case GYSH_COL_OK:      return RGB(86,  232, 146);
        case GYSH_COL_WARN:    return RGB(255, 206, 86);
        case GYSH_COL_ERR:     return RGB(255, 102, 102);
        case GYSH_COL_MUTED:   return RGB(145, 160, 180);
        default:               return RGB(232, 238, 246);
    }
}

static uint8_t emerg_vga_color(gysh_color_t col) {
    switch (col) {
        case GYSH_COL_PROMPT:  return 14; /* Yellow */
        case GYSH_COL_ACCENT:  return 11; /* Light Cyan */
        case GYSH_COL_OK:      return 10; /* Light Green */
        case GYSH_COL_WARN:    return 14; /* Yellow */
        case GYSH_COL_ERR:     return 12; /* Light Red */
        case GYSH_COL_MUTED:   return 7;  /* Light Grey */
        default:               return 15; /* White */
    }
}

static void eterm_newline(gysh_color_t col) {
    if (g_eterm.line_count < EM_MAX_LINES) {
        g_eterm.lines[g_eterm.line_count][0] = '\0';
        g_eterm.colors[g_eterm.line_count] = col;
        g_eterm.line_count++;
    } else {
        for (int i = 1; i < EM_MAX_LINES; i++) {
            memcpy(g_eterm.lines[i - 1], g_eterm.lines[i], EM_LINE_COLS);
            g_eterm.colors[i - 1] = g_eterm.colors[i];
        }
        g_eterm.lines[EM_MAX_LINES - 1][0] = '\0';
        g_eterm.colors[EM_MAX_LINES - 1] = col;
    }
    g_eterm.cur_col = 0;
}

static void eterm_clear_cb(void *userdata) {
    (void)userdata;
    memset(&g_eterm, 0, sizeof(g_eterm));
    eterm_newline(GYSH_COL_DEFAULT);
    if (!vbe_is_available()) {
        vga_text_clear(15, 0);
        vga_text_write_at(0, 0, "=== GEYSEROS EMERGENCY RECOVERY MODE (gysh) ===", 15, 4);
        vga_text_puts("\n\n");
    }
}

static void eterm_out_cb(void *userdata, const char *text, gysh_color_t col) {
    (void)userdata;
    if (!text) return;

    if (!vbe_is_available()) {
        vga_text_set_color(emerg_vga_color(col), 0);
        vga_text_puts(text);
    }

    if (g_eterm.line_count == 0) {
        eterm_newline(col);
    }

    while (*text) {
        char c = *text++;
        if (c == '\r') continue;
        if (c == '\n') {
            eterm_newline(GYSH_COL_DEFAULT);
            continue;
        }
        int row = g_eterm.line_count - 1;
        if (g_eterm.cur_col == 0) {
            g_eterm.colors[row] = col;
        }
        if (g_eterm.cur_col >= EM_LINE_COLS - 2) {
            eterm_newline(col);
            row = g_eterm.line_count - 1;
        }
        g_eterm.lines[row][g_eterm.cur_col++] = c;
        g_eterm.lines[row][g_eterm.cur_col]   = '\0';
    }
}

static const char *reason_title(emergency_reason_t reason) {
    switch (reason) {
        case EMERG_USER_REQUEST:  return "USER REQUESTED RECOVERY SESSION";
        case EMERG_BOOT_OPTION:   return "BOOT PARAMETER / STARTUP F8 SELECTION";
        case EMERG_VBE_FALLBACK:  return "VBE GRAPHICS UNAVAILABLE - SAFE FALLBACK";
        case EMERG_CPU_EXCEPTION: return "CRITICAL CPU HARDWARE EXCEPTION";
        case EMERG_KERNEL_PANIC:  return "KERNEL PANIC / FAULT CONTAINMENT";
        default:                  return "EMERGENCY DIAGNOSTIC MODE";
    }
}

static void render_emergency_vbe(emergency_reason_t reason, const char *detail,
                                 const regs_t *fault_regs, bool fatal,
                                 const char *prompt, const char *input_buf) {
    if (!vbe_is_available()) return;

    vbe_reset_clip();
    int sw = (int)vbe_width();
    int sh = (int)vbe_height();

    /* Deep crimson/slate diagnostic background */
    uint32_t hdr_bg = fatal ? RGB(138, 24, 38) : RGB(158, 92, 18);
    vbe_clear(RGB(14, 16, 24));

    /* Top Emergency Banner */
    vbe_fill_rect(0, 0, sw, 58, hdr_bg);
    vbe_fill_rect(0, 58, sw, 3, fatal ? RGB(255, 90, 100) : RGB(255, 198, 68));

    vbe_draw_text_scaled(18, 10, "GEYSEROS EMERGENCY MODE", RGB(255, 255, 255), 2);
    char sub[128];
    snprintf(sub, sizeof(sub), "Reason: %s  |  %s",
             reason_title(reason), detail ? detail : "Interactive Recovery Active");
    vbe_draw_text_clipped(20, 40, sw - 40, sub, RGB(255, 236, 200));

    int top_y = 70;

    /* Optional CPU Fault Register Dump Card */
    if (fault_regs) {
        vbe_fill_rounded_rect(16, top_y, sw - 32, 74, 5, RGB(28, 18, 26));
        vbe_draw_rect(16, top_y, sw - 32, 74, RGB(180, 60, 74));

        char r1[128], r2[128], r3[128];
        uint32_t cr2 = (fault_regs->int_no == 14) ? cpu_read_cr2() : 0;
        snprintf(r1, sizeof(r1),
                 "INT=#%02u (%s)  ERR=0x%08X  EIP=0x%08X  CS=0x%04X  EFLAGS=0x%08X",
                 fault_regs->int_no, idt_exception_name(fault_regs->int_no),
                 fault_regs->err_code, fault_regs->eip, fault_regs->cs, fault_regs->eflags);
        snprintf(r2, sizeof(r2),
                 "EAX=0x%08X  EBX=0x%08X  ECX=0x%08X  EDX=0x%08X  CR2=0x%08X",
                 fault_regs->eax, fault_regs->ebx, fault_regs->ecx, fault_regs->edx, cr2);
        snprintf(r3, sizeof(r3),
                 "ESI=0x%08X  EDI=0x%08X  EBP=0x%08X  ESP=0x%08X  DS =0x%04X",
                 fault_regs->esi, fault_regs->edi, fault_regs->ebp, fault_regs->esp_dummy, fault_regs->ds);

        vbe_draw_text_clipped(26, top_y + 8,  sw - 52, r1, RGB(255, 130, 130));
        vbe_draw_text_clipped(26, top_y + 28, sw - 52, r2, RGB(230, 215, 220));
        vbe_draw_text_clipped(26, top_y + 48, sw - 52, r3, RGB(230, 215, 220));
        top_y += 84;
    } else {
        /* Subsystem Health Strip */
        mem_stats_t ms;
        memory_get_stats(&ms);
        uint32_t fs_err = fs_check_integrity();

        vbe_fill_rounded_rect(16, top_y, sw - 32, 34, 5, RGB(22, 28, 40));
        vbe_draw_rect(16, top_y, sw - 32, 34, RGB(52, 72, 98));

        char health[140];
        snprintf(health, sizeof(health),
                 "[OK] IDT/PIC   [OK] PIT %us   [OK] Heap %u/%u KB   [%s] GeyserFS (%u nodes)   [OK] Logs: %u",
                 timer_get_seconds(),
                 ms.heap_used_bytes / 1024U, ms.heap_total_bytes / 1024U,
                 (fs_err == 0) ? "OK" : "ERR", fs_used_nodes(), klog_count());
        vbe_draw_text_clipped(26, top_y + 9, sw - 52, health, RGB(120, 230, 170));
        top_y += 44;
    }

    /* Interactive gysh Recovery Terminal Box */
    int term_h = sh - top_y - 36;
    vbe_fill_rounded_rect(16, top_y, sw - 32, term_h, 5, RGB(9, 12, 18));
    vbe_draw_rect(16, top_y, sw - 32, term_h, RGB(60, 80, 108));

    int max_vis = (term_h - 36) / 18;
    if (max_vis < 4) max_vis = 4;

    int total_lines = g_eterm.line_count;
    /* Omit trailing empty line if cursor is at column 0 */
    if (total_lines > 0 && g_eterm.lines[total_lines - 1][0] == '\0') {
        total_lines--;
    }
    int start_line = (total_lines > max_vis) ? (total_lines - max_vis) : 0;

    int draw_y = top_y + 10;
    for (int i = start_line; i < total_lines; i++) {
        vbe_draw_text_clipped(28, draw_y, sw - 56, g_eterm.lines[i],
                              emerg_vbe_color(g_eterm.colors[i]));
        draw_y += 18;
    }

    /* Prompt + Active Input Line + Blinking Block Cursor */
    int plen = (int)strlen(prompt);
    vbe_draw_text(28, draw_y, prompt, RGB(255, 198, 77));
    int inp_x = 28 + plen * FONT_WIDTH;
    vbe_draw_text_clipped(inp_x, draw_y, sw - inp_x - 36, input_buf, RGB(245, 250, 255));

    if (((timer_get_ticks() / 400U) & 1U) == 0) {
        int cur_x = inp_x + (int)strlen(input_buf) * FONT_WIDTH;
        if (cur_x < sw - 32) {
            vbe_fill_rect(cur_x, draw_y + 1, FONT_WIDTH, FONT_HEIGHT - 2, RGB(255, 198, 77));
        }
    }

    /* Bottom Helper Bar */
    const char *footer = fatal
        ? "FATAL FAULT CONTAINED  |  Commands: dmesg, fsck, mem, cpuinfo, lspci, reboot, shutdown"
        : "RECOVERY SHELL (gysh)  |  Type 'gui' to return to Desktop  |  dmesg, fsck, mem, reboot, shutdown";
    vbe_draw_text_clipped(18, sh - 24, sw - 36, footer, RGB(150, 175, 204));

    vbe_swap_buffers();
}

void emergency_enter(emergency_reason_t reason, const char *detail,
                     const regs_t *fault_regs, bool fatal) {
    /* Ensure PIC EOI is acknowledged and timer + keyboard IRQs are unmasked */
    outb(0xA0, 0x20);
    outb(0x20, 0x20);
    outb(0x21, inb(0x21) & (uint8_t)~0x03U);
    cpu_sti();

    KLOG_WARN("EMERG", "Entered Emergency Mode (%s): %s",
              reason_title(reason), detail ? detail : "ready");
    klog_sync_to_fs();

    memset(&g_eterm, 0, sizeof(g_eterm));
    eterm_newline(GYSH_COL_DEFAULT);

    if (!vbe_is_available()) {
        vga_text_init();
        vga_text_clear(15, 0);
        vga_text_write_at(0, 0, "=== GEYSEROS EMERGENCY RECOVERY MODE (VGA FALLBACK) ===", 15, 4);
        vga_text_puts("\n\n");
    }

    gysh_session_t sh;
    gysh_init(&sh, true, eterm_out_cb, eterm_clear_cb, NULL);
    gysh_print_banner(&sh);

    /* Automatically show recent kernel log entries on entry */
    eterm_out_cb(NULL, "--- Recent Kernel Log Tail (run 'dmesg' for full log) ---\n", GYSH_COL_MUTED);
    gysh_execute(&sh, "dmesg 6");

    char input[GYSH_MAX_LINE];
    input[0] = '\0';
    int hist_nav = -1;

    char prompt[64];
    gysh_format_prompt(&sh, prompt, sizeof(prompt));
    if (!vbe_is_available()) {
        vga_text_set_color(14, 0);
        vga_text_puts(prompt);
        vga_text_set_color(15, 0);
    }

    keyboard_flush();

    for (;;) {
        render_emergency_vbe(reason, detail, fault_regs, fatal, prompt, input);

        key_event_t ev;
        while (keyboard_poll(&ev)) {
            if (!ev.pressed) continue;

            size_t len = strlen(input);

            if (ev.key == '\n') {
                char echo_line[GYSH_MAX_LINE + 72];
                snprintf(echo_line, sizeof(echo_line), "%s%s\n", prompt, input);
                if (!vbe_is_available()) {
                    vga_text_putc('\n');
                } else {
                    eterm_out_cb(NULL, echo_line, GYSH_COL_PROMPT);
                }

                gysh_execute(&sh, input);
                input[0] = '\0';
                hist_nav = -1;

                if (sh.request_exit_emergency) {
                    if (fatal) {
                        eterm_out_cb(NULL, "Cannot resume Desktop after fatal CPU/Kernel fault. Use 'reboot'.\n",
                                     GYSH_COL_ERR);
                        sh.request_exit_emergency = false;
                    } else if (vbe_is_available()) {
                        KLOG_OK("EMERG", "Exiting Emergency Mode -> returning to VBE Desktop");
                        keyboard_flush();
                        return;
                    }
                }

                gysh_format_prompt(&sh, prompt, sizeof(prompt));
                if (!vbe_is_available()) {
                    vga_text_set_color(14, 0);
                    vga_text_puts(prompt);
                    vga_text_set_color(15, 0);
                }
            }
            else if (ev.key == '\b') {
                if (len > 0) {
                    input[len - 1] = '\0';
                    if (!vbe_is_available()) vga_text_putc('\b');
                }
            }
            else if (ev.key == '\t') {
                size_t old_len = len;
                if (gysh_tab_complete(&sh, input, sizeof(input)) && !vbe_is_available()) {
                    vga_text_puts(input + old_len);
                }
            }
            else if (ev.key == KEY_UP && sh.history_count > 0) {
                if (hist_nav < 0) hist_nav = sh.history_count - 1;
                else if (hist_nav > 0) hist_nav--;
                while (!vbe_is_available() && strlen(input) > 0) {
                    input[strlen(input) - 1] = '\0';
                    vga_text_putc('\b');
                }
                strcpy(input, sh.history[hist_nav]);
                if (!vbe_is_available()) vga_text_puts(input);
            }
            else if (ev.key == KEY_DOWN && sh.history_count > 0) {
                while (!vbe_is_available() && strlen(input) > 0) {
                    input[strlen(input) - 1] = '\0';
                    vga_text_putc('\b');
                }
                if (hist_nav >= 0 && hist_nav + 1 < sh.history_count) {
                    hist_nav++;
                    strcpy(input, sh.history[hist_nav]);
                } else {
                    hist_nav = -1;
                    input[0] = '\0';
                }
                if (!vbe_is_available()) vga_text_puts(input);
            }
            else if (ev.ctrl && (ev.key == 'l' || ev.key == 'L')) {
                eterm_clear_cb(NULL);
                if (!vbe_is_available()) {
                    vga_text_set_color(14, 0);
                    vga_text_puts(prompt);
                    vga_text_set_color(15, 0);
                    vga_text_puts(input);
                }
            }
            else if (ev.key >= 0x20 && ev.key < 0x7F && len + 1 < sizeof(input)) {
                input[len]     = (char)ev.key;
                input[len + 1] = '\0';
                if (!vbe_is_available()) vga_text_putc((char)ev.key);
            }
        }

        timer_sleep_ms(16);
    }
}

void kernel_panic(const char *reason) {
    KLOG_CRIT("PANIC", "%s", reason ? reason : "Unspecified kernel panic");
    emergency_enter(EMERG_KERNEL_PANIC, reason ? reason : "Kernel Panic", NULL, true);
}
