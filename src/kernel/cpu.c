#include <cpu.h>
#include <io.h>
#include <string.h>
#include <log.h>

static cpu_info_t g_cpu;

static void cpuid(uint32_t leaf, uint32_t *eax, uint32_t *ebx, uint32_t *ecx, uint32_t *edx) {
    __asm__ volatile ("cpuid"
                      : "=a"(*eax), "=b"(*ebx), "=c"(*ecx), "=d"(*edx)
                      : "a"(leaf), "c"(0));
}

void cpu_init(void) {
    memset(&g_cpu, 0, sizeof(g_cpu));

    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    cpuid(0, &eax, &ebx, &ecx, &edx);
    uint32_t max_leaf = eax;

    memcpy(&g_cpu.vendor[0], &ebx, 4);
    memcpy(&g_cpu.vendor[4], &edx, 4);
    memcpy(&g_cpu.vendor[8], &ecx, 4);
    g_cpu.vendor[12] = '\0';

    if (max_leaf >= 1) {
        cpuid(1, &eax, &ebx, &ecx, &edx);
        g_cpu.stepping = eax & 0x0FU;
        g_cpu.model    = (eax >> 4) & 0x0FU;
        g_cpu.family   = (eax >> 8) & 0x0FU;
        if (g_cpu.family == 6 || g_cpu.family == 15) {
            g_cpu.model += ((eax >> 16) & 0x0FU) << 4;
        }
        if (g_cpu.family == 15) {
            g_cpu.family += (eax >> 20) & 0xFFU;
        }

        g_cpu.has_fpu  = (edx & (1U << 0))  != 0;
        g_cpu.has_tsc  = (edx & (1U << 4))  != 0;
        g_cpu.has_msr  = (edx & (1U << 5))  != 0;
        g_cpu.has_mmx  = (edx & (1U << 23)) != 0;
        g_cpu.has_sse  = (edx & (1U << 25)) != 0;
        g_cpu.has_sse2 = (edx & (1U << 26)) != 0;
    }

    /* Extended CPUID brand string */
    cpuid(0x80000000U, &eax, &ebx, &ecx, &edx);
    if (eax >= 0x80000004U) {
        uint32_t *brand_u32 = (uint32_t *)g_cpu.brand;
        cpuid(0x80000002U, &brand_u32[0], &brand_u32[1], &brand_u32[2], &brand_u32[3]);
        cpuid(0x80000003U, &brand_u32[4], &brand_u32[5], &brand_u32[6], &brand_u32[7]);
        cpuid(0x80000004U, &brand_u32[8], &brand_u32[9], &brand_u32[10], &brand_u32[11]);
        g_cpu.brand[48] = '\0';

        /* Trim leading spaces */
        char *p = g_cpu.brand;
        while (*p == ' ') p++;
        if (p != g_cpu.brand) {
            memmove(g_cpu.brand, p, strlen(p) + 1);
        }
    } else {
        snprintf(g_cpu.brand, sizeof(g_cpu.brand), "%s Family %u Model %u",
                 g_cpu.vendor[0] ? g_cpu.vendor : "x86", g_cpu.family, g_cpu.model);
    }

    KLOG_OK("CPU", "Detected %s (%s)", g_cpu.brand, g_cpu.vendor);
}

const cpu_info_t *cpu_get_info(void) {
    return &g_cpu;
}

void cpu_reboot(void) {
    KLOG_WARN("POWER", "Initiating system reboot...");
    cpu_cli();

    /* Pulse 8042 keyboard controller CPU reset line */
    int timeout = 100000;
    while ((inb(0x64) & 0x02) && --timeout > 0) {}
    outb(0x64, 0xFE);
    io_wait();

    /* Fallback: PCI reset control register */
    outb(0xCF9, 0x06);

    /* Final fallback: load zero-length IDT and trigger triple fault */
    struct { uint16_t limit; uint32_t base; } __attribute__((packed)) null_idt = { 0, 0 };
    __asm__ volatile ("lidt %0; int3" : : "m"(null_idt));
    for (;;) { cpu_hlt(); }
}

void cpu_shutdown(void) {
    KLOG_WARN("POWER", "Initiating ACPI / VM poweroff...");
    cpu_cli();

    /* QEMU newer ACPI poweroff */
    outw(0x604, 0x2000);
    /* Bochs / older QEMU poweroff */
    outw(0xB004, 0x2000);
    /* VirtualBox ACPI poweroff */
    outw(0x4004, 0x3400);
    /* Cloud Hypervisor / QEMU isa-debug-exit */
    outw(0x501, 0x0031);

    for (;;) {
        cpu_hlt();
    }
}
