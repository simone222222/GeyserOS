#include <timer.h>
#include <stdbool.h>
#include <idt.h>
#include <io.h>

static volatile uint32_t g_ticks = 0;
static uint32_t          g_hz    = TIMER_HZ;

static void timer_irq_handler(regs_t *r) {
    (void)r;
    g_ticks++;
}

void timer_init(uint32_t hz) {
    if (hz == 0) hz = TIMER_HZ;
    g_hz = hz;

    uint32_t divisor = 1193182U / hz;
    if (divisor == 0) divisor = 1;
    if (divisor > 65535U) divisor = 65535U;

    irq_register_handler(0, timer_irq_handler);

    outb(0x43, 0x36); /* Channel 0, lobyte/hibyte, mode 3 square wave */
    outb(0x40, (uint8_t)(divisor & 0xFFU));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFFU));
}

uint32_t timer_get_ticks(void) {
    return g_ticks;
}

uint32_t timer_get_seconds(void) {
    return g_ticks / g_hz;
}

void timer_sleep_ms(uint32_t ms) {
    uint32_t target = g_ticks + ms;
    /* Check if interrupts are enabled in EFLAGS (bit 9) */
    if (cpu_eflags() & (1U << 9)) {
        while ((int32_t)(target - g_ticks) > 0) {
            cpu_hlt();
        }
    } else {
        /* Busy-wait fallback when IF=0 */
        for (uint32_t i = 0; i < ms; i++) {
            for (volatile uint32_t j = 0; j < 10000U; j++) {
                __asm__ volatile ("nop");
            }
        }
    }
}

static uint8_t cmos_read(uint8_t reg) {
    outb(0x70, reg);
    return inb(0x71);
}

static int cmos_updating(void) {
    outb(0x70, 0x0A);
    return (inb(0x71) & 0x80);
}

static uint8_t bcd_to_bin(uint8_t val) {
    return (uint8_t)((val & 0x0FU) + ((val >> 4) * 10U));
}

void rtc_read_time(rtc_time_t *out) {
    if (!out) return;

    int timeout = 10000;
    while (cmos_updating() && --timeout > 0) {}

    uint8_t sec   = cmos_read(0x00);
    uint8_t min   = cmos_read(0x02);
    uint8_t hour  = cmos_read(0x04);
    uint8_t day   = cmos_read(0x07);
    uint8_t month = cmos_read(0x08);
    uint8_t year  = cmos_read(0x09);
    uint8_t regb  = cmos_read(0x0B);

    bool is_bcd = ((regb & 0x04) == 0);
    bool is_12h = ((regb & 0x02) == 0);
    uint8_t pm  = (hour & 0x80);
    hour &= 0x7F;

    if (is_bcd) {
        sec   = bcd_to_bin(sec);
        min   = bcd_to_bin(min);
        hour  = bcd_to_bin(hour);
        day   = bcd_to_bin(day);
        month = bcd_to_bin(month);
        year  = bcd_to_bin(year);
    }

    if (is_12h) {
        if (pm && hour < 12) hour = (uint8_t)(hour + 12);
        if (!pm && hour == 12) hour = 0;
    }

    out->second = sec;
    out->minute = min;
    out->hour   = hour;
    out->day    = day;
    out->month  = month;
    out->year   = (uint16_t)(2000U + year);
}
