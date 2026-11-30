#ifndef GEYSEROS_IDT_H
#define GEYSEROS_IDT_H

#include <stdint.h>

typedef struct idt_entry {
    uint16_t base_low;
    uint16_t sel;
    uint8_t  always0;
    uint8_t  flags;
    uint16_t base_high;
} __attribute__((packed)) idt_entry_t;

typedef struct idt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed)) idt_ptr_t;

typedef struct regs {
    uint32_t ds;
    uint32_t edi, esi, ebp, esp_dummy, ebx, edx, ecx, eax;
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags;
} regs_t;

typedef void (*irq_handler_t)(regs_t *r);

void idt_init(void);
void irq_register_handler(uint8_t irq, irq_handler_t handler);
const char *idt_exception_name(uint32_t int_no);
uint32_t idt_get_irq_count(void);

#endif /* GEYSEROS_IDT_H */
