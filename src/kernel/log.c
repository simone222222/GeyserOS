#include <log.h>
#include <serial.h>
#include <timer.h>
#include <string.h>
#include <stdarg.h>
#include <vbe.h>
#include <fs.h>
#include <memory.h>

static klog_entry_t g_ring[KLOG_MAX_ENTRIES];
static uint32_t     g_head      = 0; /* Index of oldest when full */
static uint32_t     g_count     = 0;
static uint32_t     g_seq       = 0;
static uint32_t     g_revision  = 0;
static log_level_t  g_min_level = LOG_DEBUG;

void klog_init(void) {
    memset(g_ring, 0, sizeof(g_ring));
    g_head      = 0;
    g_count     = 0;
    g_seq       = 0;
    g_revision  = 1;
    g_min_level = LOG_DEBUG;
}

const char *klog_level_name(log_level_t level) {
    switch (level) {
        case LOG_DEBUG: return "DEBUG";
        case LOG_INFO:  return "INFO ";
        case LOG_OK:    return " OK  ";
        case LOG_WARN:  return "WARN ";
        case LOG_ERROR: return "ERROR";
        case LOG_CRIT:  return "CRIT ";
        default:        return "INFO ";
    }
}

uint32_t klog_level_color(log_level_t level) {
    switch (level) {
        case LOG_DEBUG: return RGB(130, 150, 175);
        case LOG_INFO:  return RGB(100, 200, 255);
        case LOG_OK:    return RGB(72,  226, 138);
        case LOG_WARN:  return RGB(255, 204, 77);
        case LOG_ERROR: return RGB(255, 96,  96);
        case LOG_CRIT:  return RGB(255, 60,  140);
        default:        return RGB(210, 220, 230);
    }
}

static const char *klog_ansi_color(log_level_t level) {
    switch (level) {
        case LOG_DEBUG: return "\033[90m";
        case LOG_INFO:  return "\033[36m";
        case LOG_OK:    return "\033[32m";
        case LOG_WARN:  return "\033[33m";
        case LOG_ERROR: return "\033[31m";
        case LOG_CRIT:  return "\033[35;1m";
        default:        return "\033[0m";
    }
}

void klog_write(log_level_t level, const char *tag, const char *fmt, ...) {
    if (level < g_min_level) return;

    uint32_t slot;
    if (g_count < KLOG_MAX_ENTRIES) {
        slot = (g_head + g_count) % KLOG_MAX_ENTRIES;
        g_count++;
    } else {
        slot = g_head;
        g_head = (g_head + 1U) % KLOG_MAX_ENTRIES;
    }

    klog_entry_t *e = &g_ring[slot];
    e->seq     = ++g_seq;
    e->tick_ms = timer_get_ticks();
    e->level   = level;
    strncpy(e->tag, tag ? tag : "KERN", KLOG_TAG_LEN - 1);
    e->tag[KLOG_TAG_LEN - 1] = '\0';

    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->msg, KLOG_MSG_LEN, fmt, ap);
    va_end(ap);

    g_revision++;

    /* Mirror formatted entry to COM1 serial debug port */
    if (serial_is_ready() && serial_get_enabled()) {
        char line[192];
        uint32_t sec = e->tick_ms / 1000U;
        uint32_t ms  = e->tick_ms % 1000U;
        snprintf(line, sizeof(line), "%s[%4u.%03u] [%s] %-8s | %s\033[0m\n",
                 klog_ansi_color(level), sec, ms, klog_level_name(level), e->tag, e->msg);
        serial_puts(line);
    }
}

void klog_clear(void) {
    g_head  = 0;
    g_count = 0;
    g_revision++;
}

void klog_set_min_level(log_level_t level) {
    g_min_level = level;
}

log_level_t klog_get_min_level(void) {
    return g_min_level;
}

uint32_t klog_count(void) {
    return g_count;
}

uint32_t klog_revision(void) {
    return g_revision;
}

bool klog_get_entry(uint32_t index, klog_entry_t *out) {
    if (index >= g_count || !out) return false;
    uint32_t slot = (g_head + index) % KLOG_MAX_ENTRIES;
    *out = g_ring[slot];
    return true;
}

bool klog_sync_to_fs(void) {
    size_t cap = (size_t)(g_count + 2U) * 160U;
    if (cap < 512U) cap = 512U;
    char *buf = (char *)kmalloc(cap);
    if (!buf) return false;

    size_t pos = 0;
    int n = snprintf(buf, cap, "=== GeyserOS Kernel & System Log (%u entries) ===\n", g_count);
    if (n > 0) pos += (size_t)n;

    for (uint32_t i = 0; i < g_count; i++) {
        klog_entry_t e;
        if (!klog_get_entry(i, &e)) continue;
        uint32_t sec = e.tick_ms / 1000U;
        uint32_t ms  = e.tick_ms % 1000U;
        if (pos + 160U >= cap) break;
        int w = snprintf(buf + pos, cap - pos, "[%4u.%03u] [%s] %-8s : %s\n",
                         sec, ms, klog_level_name(e.level), e.tag, e.msg);
        if (w > 0) pos += (size_t)w;
    }

    fs_mkdir("/logs");
    bool ok = fs_write_file("/logs/kernel.log", buf, (uint32_t)pos);
    kfree(buf);
    return ok;
}
