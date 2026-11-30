#ifndef GEYSEROS_CPU_H
#define GEYSEROS_CPU_H

#include <stdbool.h>
#include <stdint.h>

typedef struct cpu_info {
    char     vendor[16];
    char     brand[52];
    uint32_t family;
    uint32_t model;
    uint32_t stepping;
    bool     has_fpu;
    bool     has_tsc;
    bool     has_msr;
    bool     has_mmx;
    bool     has_sse;
    bool     has_sse2;
} cpu_info_t;

void              cpu_init(void);
const cpu_info_t *cpu_get_info(void);
void              cpu_reboot(void);
void              cpu_shutdown(void);

#endif /* GEYSEROS_CPU_H */
