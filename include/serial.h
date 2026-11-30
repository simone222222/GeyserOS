#ifndef GEYSEROS_SERIAL_H
#define GEYSEROS_SERIAL_H

#include <stdbool.h>
#include <stdint.h>

void serial_init(void);
bool serial_is_ready(void);
void serial_putc(char c);
void serial_puts(const char *s);
void serial_set_enabled(bool enabled);
bool serial_get_enabled(void);

#endif /* GEYSEROS_SERIAL_H */
