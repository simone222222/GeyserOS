#include <multiboot.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <io.h>
#include <gdt.h>
#include <idt.h>
#include <timer.h>
#include <memory.h>
#include <serial.h>
#include <log.h>
#include <cpu.h>
#include <pci.h>
#include <vga_text.h>
#include <vbe.h>
#include <keyboard.h>
#include <mouse.h>
#include <fs.h>
#include <startup.h>
#include <emergency.h>
#include <wm.h>

static char g_boot_cmdline[128];

void kernel_main(uint32_t magic, multiboot_info_t *mbi) {
    /* 1. Early serial & structured logger */
    serial_init();
    klog_init();

    KLOG_INFO("BOOT", "GeyserOS v1.0 booting (Multiboot magic=0x%08X)", magic);

    /* Snapshot kernel command line before heap touches high memory */
    g_boot_cmdline[0] = '\0';
    if (magic == MULTIBOOT_BOOTLOADER_MAGIC && mbi && (mbi->flags & MULTIBOOT_INFO_CMDLINE) && mbi->cmdline) {
        strncpy(g_boot_cmdline, (const char *)(uintptr_t)mbi->cmdline, sizeof(g_boot_cmdline) - 1);
        g_boot_cmdline[sizeof(g_boot_cmdline) - 1] = '\0';
        KLOG_INFO("BOOT", "Kernel cmdline: '%s'", g_boot_cmdline);
    }

    /* 2. Core x86 descriptor tables & 1000 Hz PIT timer */
    gdt_init();
    KLOG_OK("GDT", "5-segment flat 4GB Protected Mode GDT active");

    idt_init();
    KLOG_OK("IDT", "256-entry IDT & remapped 8259 PIC (0x20..0x2F) active");

    timer_init(TIMER_HZ);
    KLOG_OK("TIMER", "8253/8254 PIT configured at %u Hz", TIMER_HZ);

    /* 3. Memory manager (65 MB OS target profile) */
    memory_init((magic == MULTIBOOT_BOOTLOADER_MAGIC) ? mbi : NULL);
    mem_stats_t ms;
    memory_get_stats(&ms);
    KLOG_OK("MEM", "RAM=%u MB | Kernel Heap=0x%08X (%u KB available)",
            ms.total_ram_kb / 1024U, ms.heap_base, ms.heap_total_bytes / 1024U);

    /* 4. CPU & PCI hardware discovery */
    cpu_init();
    pci_init();

    /* 5. VBE Linear Framebuffer Graphics (with BGA + VGA text fallbacks) */
    bool vbe_ok = vbe_init((magic == MULTIBOOT_BOOTLOADER_MAGIC) ? mbi : NULL);

    /* 6. Input peripherals & interrupts online */
    keyboard_init();
    mouse_init(vbe_ok ? vbe_width() : 1024U, vbe_ok ? vbe_height() : 768U);
    cpu_sti();

    /* 7. GeyserFS virtual RAM filesystem & initial kernel log sync */
    fs_init();
    klog_sync_to_fs();

    /* Check if GRUB cmdline requested Emergency Mode */
    bool cmdline_emergency = (strstr(g_boot_cmdline, "emergency") != NULL) ||
                             (strstr(g_boot_cmdline, "recovery")  != NULL);

    if (!vbe_ok) {
        emergency_enter(EMERG_VBE_FALLBACK,
                        "No VBE graphics mode detected; running on VGA 80x25 console",
                        NULL, false);
    }

    /* 8. Animated VBE Startup Sequence (F8 / E enters Emergency Mode) */
    bool enter_emerg = startup_run(cmdline_emergency);
    if (enter_emerg) {
        emergency_enter(EMERG_BOOT_OPTION,
                        "Selected during GeyserOS Startup (type 'gui' to launch Desktop)",
                        NULL, false);
    }

    /* 9. Launch GeyserOS Desktop Environment */
    wm_init();
    KLOG_OK("BOOT", "Entering GeyserOS VBE Desktop Environment");
    klog_sync_to_fs();

    wm_run_desktop();
}
