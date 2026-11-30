#include <gdt.h>

extern void gdt_flush(uint32_t gdt_ptr_addr);

static gdt_entry_t g_gdt[5];
static gdt_ptr_t   g_gp;

static void gdt_set_gate(int num, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran) {
    g_gdt[num].base_low    = (uint16_t)(base & 0xFFFFU);
    g_gdt[num].base_middle = (uint8_t)((base >> 16) & 0xFFU);
    g_gdt[num].base_high   = (uint8_t)((base >> 24) & 0xFFU);

    g_gdt[num].limit_low   = (uint16_t)(limit & 0xFFFFU);
    g_gdt[num].granularity = (uint8_t)(((limit >> 16) & 0x0FU) | (gran & 0xF0U));
    g_gdt[num].access      = access;
}

void gdt_init(void) {
    g_gp.limit = (uint16_t)(sizeof(gdt_entry_t) * 5 - 1);
    g_gp.base  = (uint32_t)(uintptr_t)&g_gdt;

    /* 0x00: Null segment */
    gdt_set_gate(0, 0, 0, 0, 0);
    /* 0x08: Kernel Code segment (Ring 0, 4 GB flat RX) */
    gdt_set_gate(1, 0, 0xFFFFFFFFU, 0x9A, 0xCF);
    /* 0x10: Kernel Data segment (Ring 0, 4 GB flat RW) */
    gdt_set_gate(2, 0, 0xFFFFFFFFU, 0x92, 0xCF);
    /* 0x18: User Code segment (Ring 3, 4 GB flat RX) */
    gdt_set_gate(3, 0, 0xFFFFFFFFU, 0xFA, 0xCF);
    /* 0x20: User Data segment (Ring 3, 4 GB flat RW) */
    gdt_set_gate(4, 0, 0xFFFFFFFFU, 0xF2, 0xCF);

    gdt_flush((uint32_t)(uintptr_t)&g_gp);
}
