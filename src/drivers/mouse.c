#include <mouse.h>
#include <idt.h>
#include <io.h>
#include <string.h>
#include <log.h>

static volatile int     g_mx          = 512;
static volatile int     g_my          = 384;
static volatile int     g_accum_dx    = 0;
static volatile int     g_accum_dy    = 0;
static volatile uint8_t g_buttons     = 0;
static uint8_t          g_prev_btns   = 0;

static volatile bool    g_latch_lpress   = false;
static volatile bool    g_latch_lrelease = false;
static volatile bool    g_latch_rpress   = false;

static int              g_max_w       = 1024;
static int              g_max_h       = 768;
static int              g_speed       = 1;

static uint8_t          g_pkt[3];
static uint8_t          g_pkt_cycle   = 0;

static void ps2_wait_write(void) {
    int timeout = 100000;
    while ((inb(0x64) & 0x02) && --timeout > 0) {}
}

static void ps2_wait_read(void) {
    int timeout = 100000;
    while (((inb(0x64) & 0x01) == 0) && --timeout > 0) {}
}

static void mouse_write(uint8_t data) {
    ps2_wait_write();
    outb(0x64, 0xD4);
    ps2_wait_write();
    outb(0x60, data);
}

static uint8_t mouse_read(void) {
    ps2_wait_read();
    return inb(0x60);
}

static void mouse_irq_handler(regs_t *r) {
    (void)r;
    uint8_t status = inb(0x64);
    if ((status & 0x01) == 0) return;
    /* Must come from auxiliary PS/2 mouse device (bit 5) */
    if ((status & 0x20) == 0) return;

    uint8_t byte = inb(0x60);

    switch (g_pkt_cycle) {
        case 0:
            /* Bit 3 of byte 0 is always 1 in standard PS/2 packets */
            if ((byte & 0x08U) == 0) {
                return;
            }
            g_pkt[0] = byte;
            g_pkt_cycle = 1;
            break;
        case 1:
            g_pkt[1] = byte;
            g_pkt_cycle = 2;
            break;
        case 2: {
            g_pkt[2] = byte;
            g_pkt_cycle = 0;

            /* Discard packets with X or Y overflow set */
            if (g_pkt[0] & 0xC0U) {
                break;
            }

            int dx = (int)g_pkt[1];
            int dy = (int)g_pkt[2];
            if (g_pkt[0] & 0x10U) dx |= ~0xFF;
            if (g_pkt[0] & 0x20U) dy |= ~0xFF;

            dx *= g_speed;
            dy *= g_speed;

            int nx = g_mx + dx;
            int ny = g_my - dy; /* PS/2 Y is positive upward */

            if (nx < 0) nx = 0;
            if (ny < 0) ny = 0;
            if (nx >= g_max_w) nx = g_max_w - 1;
            if (ny >= g_max_h) ny = g_max_h - 1;

            g_mx = nx;
            g_my = ny;
            g_accum_dx += dx;
            g_accum_dy -= dy;

            uint8_t new_btns = g_pkt[0] & 0x07U;
            if ((new_btns & MOUSE_LEFT) && !(g_buttons & MOUSE_LEFT)) {
                g_latch_lpress = true;
            }
            if (!(new_btns & MOUSE_LEFT) && (g_buttons & MOUSE_LEFT)) {
                g_latch_lrelease = true;
            }
            if ((new_btns & MOUSE_RIGHT) && !(g_buttons & MOUSE_RIGHT)) {
                g_latch_rpress = true;
            }
            g_buttons = new_btns;
            break;
        }
        default:
            g_pkt_cycle = 0;
            break;
    }
}

void mouse_set_bounds(uint32_t screen_w, uint32_t screen_h) {
    g_max_w = (screen_w > 0) ? (int)screen_w : 1024;
    g_max_h = (screen_h > 0) ? (int)screen_h : 768;
    if (g_mx >= g_max_w) g_mx = g_max_w / 2;
    if (g_my >= g_max_h) g_my = g_max_h / 2;
}

void mouse_set_speed(int speed) {
    if (speed < 1) speed = 1;
    if (speed > 4) speed = 4;
    g_speed = speed;
}

int mouse_get_speed(void) {
    return g_speed;
}

void mouse_init(uint32_t screen_w, uint32_t screen_h) {
    mouse_set_bounds(screen_w, screen_h);
    g_mx = g_max_w / 2;
    g_my = g_max_h / 2;
    g_pkt_cycle = 0;

    /* Enable PS/2 auxiliary mouse port */
    ps2_wait_write();
    outb(0x64, 0xA8);

    /* Enable IRQ1 + IRQ12 and clear clock disable bits in 8042 command byte */
    ps2_wait_write();
    outb(0x64, 0x20);
    ps2_wait_read();
    uint8_t status = inb(0x60);
    status |= 0x03U;
    status &= (uint8_t)~0x30U;

    ps2_wait_write();
    outb(0x64, 0x60);
    ps2_wait_write();
    outb(0x60, status);

    /* Load defaults & start streaming */
    mouse_write(0xF6);
    (void)mouse_read();

    mouse_write(0xF4);
    (void)mouse_read();

    irq_register_handler(12, mouse_irq_handler);
    KLOG_OK("INPUT", "PS/2 Mouse initialized on IRQ12 (%dx%d bounds)", g_max_w, g_max_h);
}

void mouse_poll_frame(mouse_state_t *out) {
    if (!out) return;
    cpu_cli();
    int x = g_mx;
    int y = g_my;
    int dx = g_accum_dx;
    int dy = g_accum_dy;
    g_accum_dx = 0;
    g_accum_dy = 0;
    uint8_t btns = g_buttons;
    bool lp = g_latch_lpress;
    bool lr = g_latch_lrelease;
    bool rp = g_latch_rpress;
    g_latch_lpress   = false;
    g_latch_lrelease = false;
    g_latch_rpress   = false;
    cpu_sti();

    out->x             = x;
    out->y             = y;
    out->dx            = dx;
    out->dy            = dy;
    out->buttons       = btns;
    out->prev_buttons  = g_prev_btns;
    out->left_pressed  = lp || ((btns & MOUSE_LEFT) && !(g_prev_btns & MOUSE_LEFT));
    out->left_released = lr || (!(btns & MOUSE_LEFT) && (g_prev_btns & MOUSE_LEFT));
    out->right_pressed = rp || ((btns & MOUSE_RIGHT) && !(g_prev_btns & MOUSE_RIGHT));
    out->left_down     = (btns & MOUSE_LEFT) != 0;
    out->right_down    = (btns & MOUSE_RIGHT) != 0;
    out->moved         = (dx != 0 || dy != 0);

    g_prev_btns = btns;
}
