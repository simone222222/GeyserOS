#include <vbe.h>
#include <io.h>
#include <pci.h>
#include <memory.h>
#include <string.h>
#include <log.h>

/* Bochs / QEMU / VirtualBox VBE DISPI (BGA) I/O Ports */
#define BGA_INDEX_PORT       0x01CE
#define BGA_DATA_PORT        0x01CF
#define BGA_REG_ID           0x00
#define BGA_REG_XRES         0x01
#define BGA_REG_YRES         0x02
#define BGA_REG_BPP          0x03
#define BGA_REG_ENABLE       0x04
#define BGA_REG_BANK         0x05
#define BGA_REG_VIRT_WIDTH   0x06
#define BGA_REG_VIRT_HEIGHT  0x07
#define BGA_ENABLED          0x01
#define BGA_LFB_ENABLED      0x40

#define MAX_VBE_PIXELS       (1280U * 800U)

static vbe_info_state_t g_vbe;
static int g_clip_x0 = 0;
static int g_clip_y0 = 0;
static int g_clip_x1 = 0;
static int g_clip_y1 = 0;

static void bga_write(uint16_t reg, uint16_t val) {
    outw(BGA_INDEX_PORT, reg);
    outw(BGA_DATA_PORT, val);
}

static uint16_t bga_read(uint16_t reg) {
    outw(BGA_INDEX_PORT, reg);
    return inw(BGA_DATA_PORT);
}

static bool bga_probe(void) {
    uint16_t id = bga_read(BGA_REG_ID);
    return (id >= 0xB0C0U && id <= 0xB0C5U);
}

void vbe_reset_clip(void) {
    g_clip_x0 = 0;
    g_clip_y0 = 0;
    g_clip_x1 = (int)g_vbe.width;
    g_clip_y1 = (int)g_vbe.height;
}

void vbe_set_clip(int x, int y, int w, int h) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    int x1 = x + w;
    int y1 = y + h;
    if (x1 > (int)g_vbe.width)  x1 = (int)g_vbe.width;
    if (y1 > (int)g_vbe.height) y1 = (int)g_vbe.height;
    if (x1 < x) x1 = x;
    if (y1 < y) y1 = y;
    g_clip_x0 = x;
    g_clip_y0 = y;
    g_clip_x1 = x1;
    g_clip_y1 = y1;
}

bool vbe_set_mode_bga(uint32_t width, uint32_t height) {
    if (!g_vbe.bga_supported) return false;
    if (width * height > MAX_VBE_PIXELS || width < 640 || height < 480) return false;

    uint32_t bar0 = pci_find_bga_framebuffer();
    if (bar0 == 0) return false;

    bga_write(BGA_REG_ENABLE, 0x00);
    bga_write(BGA_REG_XRES, (uint16_t)width);
    bga_write(BGA_REG_YRES, (uint16_t)height);
    bga_write(BGA_REG_BPP, 32);
    bga_write(BGA_REG_VIRT_WIDTH, (uint16_t)width);
    bga_write(BGA_REG_VIRT_HEIGHT, (uint16_t)height);
    bga_write(BGA_REG_BANK, 0);
    bga_write(BGA_REG_ENABLE, BGA_ENABLED | BGA_LFB_ENABLED);

    g_vbe.phys_addr = bar0;
    g_vbe.width     = width;
    g_vbe.height    = height;
    g_vbe.pitch     = width * 4U;
    g_vbe.bpp       = 32;
    g_vbe.red_pos   = 16;
    g_vbe.green_pos = 8;
    g_vbe.blue_pos  = 0;
    g_vbe.available = true;
    strcpy(g_vbe.driver_name, "VBE/BGA Direct LFB");

    vbe_reset_clip();
    vbe_clear(RGB(10, 18, 28));
    vbe_swap_buffers();

    KLOG_OK("VBE", "Switched BGA display mode to %ux%ux32 @ 0x%08X", width, height, bar0);
    return true;
}

bool vbe_init(multiboot_info_t *mbi) {
    memset(&g_vbe, 0, sizeof(g_vbe));
    g_vbe.bga_supported = bga_probe();

    /* Allocate persistent 32-bit cached RAM backbuffer */
    g_vbe.backbuffer = (uint32_t *)kmalloc(MAX_VBE_PIXELS * sizeof(uint32_t));
    if (!g_vbe.backbuffer) {
        KLOG_ERR("VBE", "Failed to allocate VBE backbuffer in RAM");
        return false;
    }

    /* 1. Try Multiboot1 Framebuffer Info (GRUB2 standard) */
    if (mbi && (mbi->flags & MULTIBOOT_INFO_FRAMEBUFFER_INFO) &&
        mbi->framebuffer_type == MULTIBOOT_FRAMEBUFFER_TYPE_RGB &&
        mbi->framebuffer_addr_low != 0 &&
        mbi->framebuffer_width >= 320 &&
        (mbi->framebuffer_bpp == 32 || mbi->framebuffer_bpp == 24)) {

        g_vbe.phys_addr = mbi->framebuffer_addr_low;
        g_vbe.width     = mbi->framebuffer_width;
        g_vbe.height    = mbi->framebuffer_height;
        g_vbe.pitch     = mbi->framebuffer_pitch;
        g_vbe.bpp       = mbi->framebuffer_bpp;
        g_vbe.red_pos   = mbi->framebuffer_red_field_position;
        g_vbe.green_pos = mbi->framebuffer_green_field_position;
        g_vbe.blue_pos  = mbi->framebuffer_blue_field_position;
        if (g_vbe.red_pos == 0 && g_vbe.green_pos == 0 && g_vbe.blue_pos == 0) {
            g_vbe.red_pos = 16; g_vbe.green_pos = 8; g_vbe.blue_pos = 0;
        }
        g_vbe.available = true;
        strcpy(g_vbe.driver_name, "Multiboot VBE 2.0/3.0 LFB");
    }
    /* 2. Fallback: Multiboot1 Legacy VBE Mode Info Table */
    else if (mbi && (mbi->flags & MULTIBOOT_INFO_VBE_INFO) && mbi->vbe_mode_info != 0) {
        const vbe_mode_info_t *vmi = (const vbe_mode_info_t *)(uintptr_t)mbi->vbe_mode_info;
        if (vmi->framebuffer != 0 && vmi->width >= 320 && (vmi->bpp == 32 || vmi->bpp == 24)) {
            g_vbe.phys_addr = vmi->framebuffer;
            g_vbe.width     = vmi->width;
            g_vbe.height    = vmi->height;
            g_vbe.pitch     = vmi->pitch;
            g_vbe.bpp       = vmi->bpp;
            g_vbe.red_pos   = vmi->red_position ? vmi->red_position : 16;
            g_vbe.green_pos = vmi->green_position ? vmi->green_position : 8;
            g_vbe.blue_pos  = vmi->blue_position;
            g_vbe.available = true;
            strcpy(g_vbe.driver_name, "VESA BIOS VBE ModeInfo");
        }
    }

    /* 3. Fallback: Direct Bochs/QEMU/VirtualBox VBE DISPI initialization (e.g. qemu -kernel) */
    if (!g_vbe.available && g_vbe.bga_supported) {
        if (vbe_set_mode_bga(1024, 768)) {
            return true;
        }
    }

    if (!g_vbe.available) {
        KLOG_WARN("VBE", "No linear VBE graphics framebuffer available; using VGA text fallback");
        return false;
    }

    /* Clamp backbuffer working area if bootloader selected > 1280x800 */
    if (g_vbe.width * g_vbe.height > MAX_VBE_PIXELS) {
        uint32_t needed = g_vbe.width * g_vbe.height * sizeof(uint32_t);
        uint32_t *bigger = (uint32_t *)kmalloc(needed);
        if (bigger) {
            kfree(g_vbe.backbuffer);
            g_vbe.backbuffer = bigger;
        } else {
            g_vbe.height = MAX_VBE_PIXELS / g_vbe.width;
        }
    }

    vbe_reset_clip();
    vbe_clear(RGB(8, 14, 24));
    vbe_swap_buffers();

    KLOG_OK("VBE", "%s: %ux%ux%u pitch=%u fb=0x%08X",
            g_vbe.driver_name, g_vbe.width, g_vbe.height, g_vbe.bpp, g_vbe.pitch, g_vbe.phys_addr);
    return true;
}

const vbe_info_state_t *vbe_get_info(void) {
    return &g_vbe;
}

uint32_t vbe_width(void) {
    return g_vbe.width;
}

uint32_t vbe_height(void) {
    return g_vbe.height;
}

bool vbe_is_available(void) {
    return g_vbe.available;
}

void vbe_clear(uint32_t color) {
    if (!g_vbe.available || !g_vbe.backbuffer) return;
    memset32(g_vbe.backbuffer, color, g_vbe.width * g_vbe.height);
}

void vbe_put_pixel(int x, int y, uint32_t color) {
    if (x < g_clip_x0 || x >= g_clip_x1 || y < g_clip_y0 || y >= g_clip_y1) return;
    g_vbe.backbuffer[(uint32_t)y * g_vbe.width + (uint32_t)x] = color;
}

uint32_t vbe_get_pixel(int x, int y) {
    if (x < 0 || x >= (int)g_vbe.width || y < 0 || y >= (int)g_vbe.height) return 0;
    return g_vbe.backbuffer[(uint32_t)y * g_vbe.width + (uint32_t)x];
}

uint32_t vbe_blend_color(uint32_t bg, uint32_t fg, uint8_t alpha) {
    uint32_t inv = 255U - alpha;
    uint32_t r = (((fg >> 16) & 0xFFU) * alpha + ((bg >> 16) & 0xFFU) * inv) >> 8;
    uint32_t g = (((fg >> 8)  & 0xFFU) * alpha + ((bg >> 8)  & 0xFFU) * inv) >> 8;
    uint32_t b = ((fg & 0xFFU) * alpha + (bg & 0xFFU) * inv) >> 8;
    return (r << 16) | (g << 8) | b;
}

void vbe_put_pixel_alpha(int x, int y, uint32_t color, uint8_t alpha) {
    if (x < g_clip_x0 || x >= g_clip_x1 || y < g_clip_y0 || y >= g_clip_y1) return;
    uint32_t idx = (uint32_t)y * g_vbe.width + (uint32_t)x;
    g_vbe.backbuffer[idx] = vbe_blend_color(g_vbe.backbuffer[idx], color, alpha);
}

void vbe_fill_rect(int x, int y, int w, int h, uint32_t color) {
    if (w <= 0 || h <= 0 || !g_vbe.available) return;
    int x0 = (x < g_clip_x0) ? g_clip_x0 : x;
    int y0 = (y < g_clip_y0) ? g_clip_y0 : y;
    int x1 = (x + w > g_clip_x1) ? g_clip_x1 : (x + w);
    int y1 = (y + h > g_clip_y1) ? g_clip_y1 : (y + h);
    if (x0 >= x1 || y0 >= y1) return;

    size_t span = (size_t)(x1 - x0);
    for (int row = y0; row < y1; row++) {
        memset32(&g_vbe.backbuffer[(uint32_t)row * g_vbe.width + (uint32_t)x0], color, span);
    }
}

void vbe_fill_rect_alpha(int x, int y, int w, int h, uint32_t color, uint8_t alpha) {
    if (w <= 0 || h <= 0 || !g_vbe.available) return;
    int x0 = (x < g_clip_x0) ? g_clip_x0 : x;
    int y0 = (y < g_clip_y0) ? g_clip_y0 : y;
    int x1 = (x + w > g_clip_x1) ? g_clip_x1 : (x + w);
    int y1 = (y + h > g_clip_y1) ? g_clip_y1 : (y + h);
    if (x0 >= x1 || y0 >= y1) return;

    for (int row = y0; row < y1; row++) {
        uint32_t *dst = &g_vbe.backbuffer[(uint32_t)row * g_vbe.width + (uint32_t)x0];
        for (int col = x0; col < x1; col++) {
            *dst = vbe_blend_color(*dst, color, alpha);
            dst++;
        }
    }
}

void vbe_draw_hline(int x, int y, int w, uint32_t color) {
    vbe_fill_rect(x, y, w, 1, color);
}

void vbe_draw_vline(int x, int y, int h, uint32_t color) {
    vbe_fill_rect(x, y, 1, h, color);
}

void vbe_draw_rect(int x, int y, int w, int h, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    vbe_draw_hline(x, y, w, color);
    vbe_draw_hline(x, y + h - 1, w, color);
    vbe_draw_vline(x, y, h, color);
    vbe_draw_vline(x + w - 1, y, h, color);
}

void vbe_fill_rounded_rect(int x, int y, int w, int h, int radius, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    if (radius <= 1) {
        vbe_fill_rect(x, y, w, h, color);
        return;
    }
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;

    vbe_fill_rect(x + radius, y, w - 2 * radius, h, color);
    vbe_fill_rect(x, y + radius, radius, h - 2 * radius, color);
    vbe_fill_rect(x + w - radius, y + radius, radius, h - 2 * radius, color);

    int r2 = radius * radius;
    for (int dy = 0; dy < radius; dy++) {
        for (int dx = 0; dx < radius; dx++) {
            int ox = radius - 1 - dx;
            int oy = radius - 1 - dy;
            if (ox * ox + oy * oy <= r2) {
                vbe_put_pixel(x + dx, y + dy, color);
                vbe_put_pixel(x + w - 1 - dx, y + dy, color);
                vbe_put_pixel(x + dx, y + h - 1 - dy, color);
                vbe_put_pixel(x + w - 1 - dx, y + h - 1 - dy, color);
            }
        }
    }
}

void vbe_fill_gradient_v(int x, int y, int w, int h, uint32_t top_color, uint32_t bottom_color) {
    if (w <= 0 || h <= 0) return;
    int r0 = (int)((top_color >> 16) & 0xFFU);
    int g0 = (int)((top_color >> 8)  & 0xFFU);
    int b0 = (int)(top_color & 0xFFU);
    int r1 = (int)((bottom_color >> 16) & 0xFFU);
    int g1 = (int)((bottom_color >> 8)  & 0xFFU);
    int b1 = (int)(bottom_color & 0xFFU);

    int denom = (h > 1) ? (h - 1) : 1;
    for (int i = 0; i < h; i++) {
        int r = r0 + ((r1 - r0) * i) / denom;
        int g = g0 + ((g1 - g0) * i) / denom;
        int b = b0 + ((b1 - b0) * i) / denom;
        vbe_fill_rect(x, y + i, w, 1, RGB(r, g, b));
    }
}

void vbe_fill_gradient_h(int x, int y, int w, int h, uint32_t left_color, uint32_t right_color) {
    if (w <= 0 || h <= 0) return;
    int r0 = (int)((left_color >> 16) & 0xFFU);
    int g0 = (int)((left_color >> 8)  & 0xFFU);
    int b0 = (int)(left_color & 0xFFU);
    int r1 = (int)((right_color >> 16) & 0xFFU);
    int g1 = (int)((right_color >> 8)  & 0xFFU);
    int b1 = (int)(right_color & 0xFFU);

    int denom = (w > 1) ? (w - 1) : 1;
    for (int i = 0; i < w; i++) {
        int r = r0 + ((r1 - r0) * i) / denom;
        int g = g0 + ((g1 - g0) * i) / denom;
        int b = b0 + ((b1 - b0) * i) / denom;
        vbe_fill_rect(x + i, y, 1, h, RGB(r, g, b));
    }
}

void vbe_draw_line(int x0, int y0, int x1, int y1, uint32_t color) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? -(y1 - y0) : -(y0 - y1);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        vbe_put_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void vbe_draw_circle(int cx, int cy, int r, uint32_t color) {
    int x = 0;
    int y = r;
    int d = 3 - 2 * r;
    while (y >= x) {
        vbe_put_pixel(cx + x, cy + y, color);
        vbe_put_pixel(cx - x, cy + y, color);
        vbe_put_pixel(cx + x, cy - y, color);
        vbe_put_pixel(cx - x, cy - y, color);
        vbe_put_pixel(cx + y, cy + x, color);
        vbe_put_pixel(cx - y, cy + x, color);
        vbe_put_pixel(cx + y, cy - x, color);
        vbe_put_pixel(cx - y, cy - x, color);
        x++;
        if (d > 0) {
            y--;
            d = d + 4 * (x - y) + 10;
        } else {
            d = d + 4 * x + 6;
        }
    }
}

void vbe_fill_circle(int cx, int cy, int r, uint32_t color) {
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r2) {
                vbe_put_pixel(cx + dx, cy + dy, color);
            }
        }
    }
}

void vbe_draw_char(int x, int y, char c, uint32_t fg) {
    uint8_t uc = (uint8_t)c;
    if (uc < 0x20 || uc > 0x7F) uc = '?';
    const uint8_t *glyph = g_font8x16[uc];
    for (int row = 0; row < 16; row++) {
        uint8_t bits = glyph[row];
        if (!bits) continue;
        for (int col = 0; col < 8; col++) {
            if (bits & (0x80U >> col)) {
                vbe_put_pixel(x + col, y + row, fg);
            }
        }
    }
}

void vbe_draw_char_bg(int x, int y, char c, uint32_t fg, uint32_t bg) {
    uint8_t uc = (uint8_t)c;
    if (uc < 0x20 || uc > 0x7F) uc = '?';
    const uint8_t *glyph = g_font8x16[uc];
    for (int row = 0; row < 16; row++) {
        uint8_t bits = glyph[row];
        for (int col = 0; col < 8; col++) {
            vbe_put_pixel(x + col, y + row, (bits & (0x80U >> col)) ? fg : bg);
        }
    }
}

void vbe_draw_char_scaled(int x, int y, char c, uint32_t fg, int scale) {
    if (scale <= 1) {
        vbe_draw_char(x, y, c, fg);
        return;
    }
    uint8_t uc = (uint8_t)c;
    if (uc < 0x20 || uc > 0x7F) uc = '?';
    const uint8_t *glyph = g_font8x16[uc];
    for (int row = 0; row < 16; row++) {
        uint8_t bits = glyph[row];
        if (!bits) continue;
        for (int col = 0; col < 8; col++) {
            if (bits & (0x80U >> col)) {
                vbe_fill_rect(x + col * scale, y + row * scale, scale, scale, fg);
            }
        }
    }
}

void vbe_draw_text(int x, int y, const char *s, uint32_t fg) {
    if (!s) return;
    int cx = x;
    while (*s) {
        if (*s == '\n') {
            cx = x;
            y += FONT_HEIGHT;
        } else {
            vbe_draw_char(cx, y, *s, fg);
            cx += FONT_WIDTH;
        }
        s++;
    }
}

void vbe_draw_text_bg(int x, int y, const char *s, uint32_t fg, uint32_t bg) {
    if (!s) return;
    int cx = x;
    while (*s) {
        if (*s == '\n') {
            cx = x;
            y += FONT_HEIGHT;
        } else {
            vbe_draw_char_bg(cx, y, *s, fg, bg);
            cx += FONT_WIDTH;
        }
        s++;
    }
}

void vbe_draw_text_clipped(int x, int y, int max_px, const char *s, uint32_t fg) {
    if (!s || max_px <= 0) return;
    int max_chars = max_px / FONT_WIDTH;
    int i = 0;
    while (s[i] && i < max_chars) {
        vbe_draw_char(x + i * FONT_WIDTH, y, s[i], fg);
        i++;
    }
}

void vbe_draw_text_scaled(int x, int y, const char *s, uint32_t fg, int scale) {
    if (!s) return;
    int cx = x;
    while (*s) {
        vbe_draw_char_scaled(cx, y, *s, fg, scale);
        cx += FONT_WIDTH * scale;
        s++;
    }
}

void vbe_blit_buffer(int dst_x, int dst_y, int w, int h, const uint32_t *pixels) {
    if (!pixels || w <= 0 || h <= 0 || !g_vbe.available) return;
    for (int row = 0; row < h; row++) {
        int py = dst_y + row;
        if (py < g_clip_y0 || py >= g_clip_y1) continue;
        const uint32_t *src_row = &pixels[row * w];
        for (int col = 0; col < w; col++) {
            int px = dst_x + col;
            if (px >= g_clip_x0 && px < g_clip_x1) {
                g_vbe.backbuffer[(uint32_t)py * g_vbe.width + (uint32_t)px] = src_row[col];
            }
        }
    }
}

void vbe_swap_buffers(void) {
    if (!g_vbe.available || !g_vbe.backbuffer || g_vbe.phys_addr == 0) return;

    uint8_t *vram = (uint8_t *)(uintptr_t)g_vbe.phys_addr;
    uint32_t w    = g_vbe.width;
    uint32_t h    = g_vbe.height;

    if (g_vbe.bpp == 32 && g_vbe.red_pos == 16 && g_vbe.green_pos == 8 && g_vbe.blue_pos == 0) {
        /* Fast path: standard 32-bit 0x00RRGGBB linear framebuffer */
        if (g_vbe.pitch == w * 4U) {
            memcpy(vram, g_vbe.backbuffer, w * h * 4U);
        } else {
            for (uint32_t y = 0; y < h; y++) {
                memcpy(vram + y * g_vbe.pitch, &g_vbe.backbuffer[y * w], w * 4U);
            }
        }
    } else if (g_vbe.bpp == 32) {
        /* Custom 32-bit channel positions (e.g. UEFI BGRR) */
        for (uint32_t y = 0; y < h; y++) {
            uint32_t *dst = (uint32_t *)(vram + y * g_vbe.pitch);
            const uint32_t *src = &g_vbe.backbuffer[y * w];
            for (uint32_t x = 0; x < w; x++) {
                uint32_t c = src[x];
                uint32_t r = (c >> 16) & 0xFFU;
                uint32_t g = (c >> 8)  & 0xFFU;
                uint32_t b = c & 0xFFU;
                dst[x] = (r << g_vbe.red_pos) | (g << g_vbe.green_pos) | (b << g_vbe.blue_pos);
            }
        }
    } else if (g_vbe.bpp == 24) {
        /* 24-bit packed BGR VBE modes */
        for (uint32_t y = 0; y < h; y++) {
            uint8_t *dst = vram + y * g_vbe.pitch;
            const uint32_t *src = &g_vbe.backbuffer[y * w];
            for (uint32_t x = 0; x < w; x++) {
                uint32_t c = src[x];
                dst[x * 3 + 0] = (uint8_t)(c & 0xFFU);
                dst[x * 3 + 1] = (uint8_t)((c >> 8) & 0xFFU);
                dst[x * 3 + 2] = (uint8_t)((c >> 16) & 0xFFU);
            }
        }
    }
}
