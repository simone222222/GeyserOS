#ifndef GEYSEROS_VGA_TEXT_H
#define GEYSEROS_VGA_TEXT_H

#include <stdint.h>

#define VGA_TEXT_WIDTH  80
#define VGA_TEXT_HEIGHT 25

void vga_text_init(void);
void vga_text_clear(uint8_t fg, uint8_t bg);
void vga_text_set_color(uint8_t fg, uint8_t bg);
void vga_text_putc(char c);
void vga_text_puts(const char *s);
void vga_text_write_at(int x, int y, const char *s, uint8_t fg, uint8_t bg);

#endif /* GEYSEROS_VGA_TEXT_H */
