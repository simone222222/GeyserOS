#include <vga_text.h>
#include <io.h>
#include <string.h>

static volatile uint16_t *const g_vga_mem = (volatile uint16_t *)0xB8000;
static int     g_cx   = 0;
static int     g_cy   = 0;
static uint8_t g_attr = 0x0F;

static void vga_update_cursor(void) {
    uint16_t pos = (uint16_t)(g_cy * VGA_TEXT_WIDTH + g_cx);
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFFU));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFFU));
}

void vga_text_init(void) {
    /* Enable standard scanline cursor (14..15) */
    outb(0x3D4, 0x0A);
    outb(0x3D5, (inb(0x3D5) & 0xC0U) | 14U);
    outb(0x3D4, 0x0B);
    outb(0x3D5, (inb(0x3D5) & 0xE0U) | 15U);
    vga_text_clear(15, 0);
}

void vga_text_set_color(uint8_t fg, uint8_t bg) {
    g_attr = (uint8_t)((fg & 0x0FU) | ((bg & 0x0FU) << 4));
}

void vga_text_clear(uint8_t fg, uint8_t bg) {
    vga_text_set_color(fg, bg);
    uint16_t blank = (uint16_t)' ' | ((uint16_t)g_attr << 8);
    for (int i = 0; i < VGA_TEXT_WIDTH * VGA_TEXT_HEIGHT; i++) {
        g_vga_mem[i] = blank;
    }
    g_cx = 0;
    g_cy = 0;
    vga_update_cursor();
}

static void vga_scroll_if_needed(void) {
    if (g_cy < VGA_TEXT_HEIGHT) return;
    for (int y = 0; y < VGA_TEXT_HEIGHT - 1; y++) {
        for (int x = 0; x < VGA_TEXT_WIDTH; x++) {
            g_vga_mem[y * VGA_TEXT_WIDTH + x] = g_vga_mem[(y + 1) * VGA_TEXT_WIDTH + x];
        }
    }
    uint16_t blank = (uint16_t)' ' | ((uint16_t)g_attr << 8);
    for (int x = 0; x < VGA_TEXT_WIDTH; x++) {
        g_vga_mem[(VGA_TEXT_HEIGHT - 1) * VGA_TEXT_WIDTH + x] = blank;
    }
    g_cy = VGA_TEXT_HEIGHT - 1;
}

void vga_text_putc(char c) {
    if (c == '\n') {
        g_cx = 0;
        g_cy++;
    } else if (c == '\r') {
        g_cx = 0;
    } else if (c == '\b') {
        if (g_cx > 0) {
            g_cx--;
            g_vga_mem[g_cy * VGA_TEXT_WIDTH + g_cx] = (uint16_t)' ' | ((uint16_t)g_attr << 8);
        }
    } else if (c == '\t') {
        g_cx = (g_cx + 4) & ~3;
        if (g_cx >= VGA_TEXT_WIDTH) {
            g_cx = 0;
            g_cy++;
        }
    } else if ((uint8_t)c >= 0x20) {
        g_vga_mem[g_cy * VGA_TEXT_WIDTH + g_cx] = (uint16_t)(uint8_t)c | ((uint16_t)g_attr << 8);
        g_cx++;
        if (g_cx >= VGA_TEXT_WIDTH) {
            g_cx = 0;
            g_cy++;
        }
    }
    vga_scroll_if_needed();
    vga_update_cursor();
}

void vga_text_puts(const char *s) {
    if (!s) return;
    while (*s) {
        vga_text_putc(*s++);
    }
}

void vga_text_write_at(int x, int y, const char *s, uint8_t fg, uint8_t bg) {
    if (!s || y < 0 || y >= VGA_TEXT_HEIGHT) return;
    uint8_t attr = (uint8_t)((fg & 0x0FU) | ((bg & 0x0FU) << 4));
    while (*s && x < VGA_TEXT_WIDTH) {
        if (x >= 0) {
            g_vga_mem[y * VGA_TEXT_WIDTH + x] = (uint16_t)(uint8_t)(*s) | ((uint16_t)attr << 8);
        }
        x++;
        s++;
    }
}
