#include <serial.h>
#include <io.h>

#define COM1_PORT 0x3F8

static bool g_serial_ready   = false;
static bool g_serial_enabled = true;

void serial_init(void) {
    outb(COM1_PORT + 1, 0x00); /* Disable all UART interrupts */
    outb(COM1_PORT + 3, 0x80); /* Enable DLAB (set baud rate divisor) */
    outb(COM1_PORT + 0, 0x03); /* Divisor 3 -> 38400 baud */
    outb(COM1_PORT + 1, 0x00);
    outb(COM1_PORT + 3, 0x03); /* 8 bits, no parity, one stop bit */
    outb(COM1_PORT + 2, 0xC7); /* Enable FIFO, clear them, 14-byte threshold */
    outb(COM1_PORT + 4, 0x1E); /* Loopback mode to test serial chip */
    outb(COM1_PORT + 0, 0xAE);

    if (inb(COM1_PORT + 0) != 0xAE) {
        g_serial_ready = false;
        return;
    }

    outb(COM1_PORT + 4, 0x0F); /* Normal operation mode (IRQs/RTS/DSR enabled) */
    g_serial_ready = true;
}

bool serial_is_ready(void) {
    return g_serial_ready;
}

void serial_set_enabled(bool enabled) {
    g_serial_enabled = enabled;
}

bool serial_get_enabled(void) {
    return g_serial_enabled;
}

void serial_putc(char c) {
    if (!g_serial_ready || !g_serial_enabled) return;
    int timeout = 10000;
    while (((inb(COM1_PORT + 5) & 0x20) == 0) && --timeout > 0) {}
    outb(COM1_PORT, (uint8_t)c);
}

void serial_puts(const char *s) {
    if (!s || !g_serial_ready || !g_serial_enabled) return;
    while (*s) {
        if (*s == '\n') {
            serial_putc('\r');
        }
        serial_putc(*s++);
    }
}
