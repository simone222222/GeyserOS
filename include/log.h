#ifndef GEYSEROS_LOG_H
#define GEYSEROS_LOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KLOG_MAX_ENTRIES  512
#define KLOG_TAG_LEN      12
#define KLOG_MSG_LEN      112

typedef enum log_level {
    LOG_DEBUG = 0,
    LOG_INFO  = 1,
    LOG_OK    = 2,
    LOG_WARN  = 3,
    LOG_ERROR = 4,
    LOG_CRIT  = 5
} log_level_t;

typedef struct klog_entry {
    uint32_t    seq;
    uint32_t    tick_ms;
    log_level_t level;
    char        tag[KLOG_TAG_LEN];
    char        msg[KLOG_MSG_LEN];
} klog_entry_t;

void        klog_init(void);
void        klog_write(log_level_t level, const char *tag, const char *fmt, ...);
void        klog_clear(void);
void        klog_set_min_level(log_level_t level);
log_level_t klog_get_min_level(void);
uint32_t    klog_count(void);
uint32_t    klog_revision(void);
bool        klog_get_entry(uint32_t index, klog_entry_t *out);
const char *klog_level_name(log_level_t level);
uint32_t    klog_level_color(log_level_t level);
bool        klog_sync_to_fs(void);

#define KLOG_DBG(tag, fmt, ...)  klog_write(LOG_DEBUG, tag, fmt, ##__VA_ARGS__)
#define KLOG_INFO(tag, fmt, ...) klog_write(LOG_INFO,  tag, fmt, ##__VA_ARGS__)
#define KLOG_OK(tag, fmt, ...)   klog_write(LOG_OK,    tag, fmt, ##__VA_ARGS__)
#define KLOG_WARN(tag, fmt, ...) klog_write(LOG_WARN,  tag, fmt, ##__VA_ARGS__)
#define KLOG_ERR(tag, fmt, ...)  klog_write(LOG_ERROR, tag, fmt, ##__VA_ARGS__)
#define KLOG_CRIT(tag, fmt, ...) klog_write(LOG_CRIT,  tag, fmt, ##__VA_ARGS__)

#endif /* GEYSEROS_LOG_H */
