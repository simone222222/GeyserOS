#ifndef GEYSEROS_EMERGENCY_H
#define GEYSEROS_EMERGENCY_H

#include <stdbool.h>
#include <idt.h>

typedef enum emergency_reason {
    EMERG_USER_REQUEST  = 0,
    EMERG_BOOT_OPTION   = 1,
    EMERG_VBE_FALLBACK  = 2,
    EMERG_CPU_EXCEPTION = 3,
    EMERG_KERNEL_PANIC  = 4
} emergency_reason_t;

/* Enters interactive GeyserOS Emergency Mode.
 * If fatal == false and VBE is available, the user can type 'gui' or 'resume'
 * in gysh to return to the Desktop! Otherwise it stays in Emergency Mode until reboot/shutdown. */
void emergency_enter(emergency_reason_t reason, const char *detail, const regs_t *fault_regs, bool fatal);
void kernel_panic(const char *reason);

#endif /* GEYSEROS_EMERGENCY_H */
