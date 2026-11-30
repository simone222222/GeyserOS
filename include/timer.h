#ifndef GEYSEROS_TIMER_H
#define GEYSEROS_TIMER_H

#include <stdint.h>

#define TIMER_HZ 1000U

typedef struct rtc_time {
    uint8_t  second;
    uint8_t  minute;
    uint8_t  hour;
    uint8_t  day;
    uint8_t  month;
    uint16_t year;
} rtc_time_t;

void     timer_init(uint32_t hz);
uint32_t timer_get_ticks(void);
uint32_t timer_get_seconds(void);
void     timer_sleep_ms(uint32_t ms);
void     rtc_read_time(rtc_time_t *out);

#endif /* GEYSEROS_TIMER_H */
