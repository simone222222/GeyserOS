#ifndef GEYSEROS_VBE_H
#define GEYSEROS_VBE_H

#include <stdbool.h>
#include <stdint.h>
#include <multiboot.h>

#define RGB(r, g, b) ((((uint32_t)(r) & 0xFFU) << 16) | (((uint32_t)(g) & 0xFFU) << 8) | ((uint32_t)(b) & 0xFFU))

#define FONT_WIDTH  8
#define FONT_HEIGHT 16

typedef struct vbe_info_state {
    bool      available;
    bool      bga_supported;
    uint32_t  phys_addr;
    uint32_t  width;
    uint32_t  height;
    uint32_t  pitch;
    uint8_t   bpp;
    uint8_t   red_pos;
    uint8_t   green_pos;
    uint8_t   blue_pos;
    char      driver_name[32];
    uint32_t *backbuffer;
} vbe_info_state_t;

extern const uint8_t g_font8x16[256][16];

bool                    vbe_init(multiboot_info_t *mbi);
bool                    vbe_set_mode_bga(uint32_t width, uint32_t height);
const vbe_info_state_t *vbe_get_info(void);
uint32_t                vbe_width(void);
uint32_t                vbe_height(void);
bool                    vbe_is_available(void);

void     vbe_clear(uint32_t color);
void     vbe_put_pixel(int x, int y, uint32_t color);
uint32_t vbe_get_pixel(int x, int y);
void     vbe_put_pixel_alpha(int x, int y, uint32_t color, uint8_t alpha);
uint32_t vbe_blend_color(uint32_t bg, uint32_t fg, uint8_t alpha);

void     vbe_fill_rect(int x, int y, int w, int h, uint32_t color);
void     vbe_fill_rect_alpha(int x, int y, int w, int h, uint32_t color, uint8_t alpha);
void     vbe_draw_rect(int x, int y, int w, int h, uint32_t color);
void     vbe_fill_rounded_rect(int x, int y, int w, int h, int radius, uint32_t color);
void     vbe_fill_gradient_v(int x, int y, int w, int h, uint32_t top_color, uint32_t bottom_color);
void     vbe_fill_gradient_h(int x, int y, int w, int h, uint32_t left_color, uint32_t right_color);
void     vbe_draw_hline(int x, int y, int w, uint32_t color);
void     vbe_draw_vline(int x, int y, int h, uint32_t color);
void     vbe_draw_line(int x0, int y0, int x1, int y1, uint32_t color);
void     vbe_draw_circle(int cx, int cy, int r, uint32_t color);
void     vbe_fill_circle(int cx, int cy, int r, uint32_t color);

void     vbe_draw_char(int x, int y, char c, uint32_t fg);
void     vbe_draw_char_bg(int x, int y, char c, uint32_t fg, uint32_t bg);
void     vbe_draw_char_scaled(int x, int y, char c, uint32_t fg, int scale);
void     vbe_draw_text(int x, int y, const char *s, uint32_t fg);
void     vbe_draw_text_bg(int x, int y, const char *s, uint32_t fg, uint32_t bg);
void     vbe_draw_text_clipped(int x, int y, int max_px, const char *s, uint32_t fg);
void     vbe_draw_text_scaled(int x, int y, const char *s, uint32_t fg, int scale);

void     vbe_blit_buffer(int dst_x, int dst_y, int w, int h, const uint32_t *pixels);
void     vbe_set_clip(int x, int y, int w, int h);
void     vbe_reset_clip(void);
void     vbe_swap_buffers(void);

#endif /* GEYSEROS_VBE_H */
