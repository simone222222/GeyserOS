#include <idt.h>
#include <io.h>
#include <string.h>
#include <log.h>
#include <emergency.h>

extern void idt_flush(uint32_t idt_ptr_addr);

/* ISR stubs from boot/interrupts.s */
extern void isr0(void);  extern void isr1(void);  extern void isr2(void);  extern void isr3(void);
extern void isr4(void);  extern void isr5(void);  extern void isr6(void);  extern void isr7(void);
extern void isr8(void);  extern void isr9(void);  extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr14(void); extern void isr15(void);
extern void isr16(void); extern void isr17(void); extern void isr18(void); extern void isr19(void);
extern void isr20(void); extern void isr21(void); extern void isr22(void); extern void isr23(void);
extern void isr24(void); extern void isr25(void); extern void isr26(void); extern void isr27(void);
extern void isr28(void); extern void isr29(void); extern void isr30(void); extern void isr31(void);

extern void irq0(void);  extern void irq1(void);  extern void irq2(void);  extern void irq3(void);
extern void irq4(void);  extern void irq5(void);  extern void irq6(void);  extern void irq7(void);
extern void irq8(void);  extern void irq9(void);  extern void irq10(void); extern void irq11(void);
extern void irq12(void); extern void irq13(void); extern void irq14(void); extern void irq15(void);

static idt_entry_t   g_idt[256];
static idt_ptr_t     g_idtp;
static irq_handler_t g_irq_handlers[16];
static volatile uint32_t g_irq_total_count = 0;

static const char *const g_exc_names[32] = {
    "Divide-by-Zero Error (#DE)",
    "Debug (#DB)",
    "Non-Maskable Interrupt (NMI)",
    "Breakpoint (#BP)",
    "Overflow (#OF)",
    "Bound Range Exceeded (#BR)",
    "Invalid Opcode (#UD)",
    "Device Not Available (#NM)",
    "Double Fault (#DF)",
    "Coprocessor Segment Overrun",
    "Invalid TSS (#TS)",
    "Segment Not Present (#NP)",
    "Stack-Segment Fault (#SS)",
    "General Protection Fault (#GP)",
    "Page Fault (#PF)",
    "Reserved Exception #15",
    "x87 Floating-Point Exception (#MF)",
    "Alignment Check (#AC)",
    "Machine Check (#MC)",
    "SIMD Floating-Point Exception (#XM)",
    "Virtualization Exception (#VE)",
    "Control Protection Exception (#CP)",
    "Reserved #22", "Reserved #23", "Reserved #24", "Reserved #25",
    "Reserved #26", "Reserved #27", "Reserved #28", "Reserved #29",
    "Security Exception (#SX)", "Reserved #31"
};

static void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags) {
    g_idt[num].base_low  = (uint16_t)(base & 0xFFFFU);
    g_idt[num].base_high = (uint16_t)((base >> 16) & 0xFFFFU);
    g_idt[num].sel       = sel;
    g_idt[num].always0   = 0;
    g_idt[num].flags     = flags;
}

static void pic_remap(void) {
    /* ICW1: start initialization in cascade mode */
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();

    /* ICW2: Master PIC vector offset 0x20 (32), Slave PIC vector offset 0x28 (40) */
    outb(0x21, 0x20); io_wait();
    outb(0xA1, 0x28); io_wait();

    /* ICW3: tell Master PIC about Slave at IRQ2 (0000 0100), tell Slave its cascade identity (2) */
    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();

    /* ICW4: 8086/88 mode */
    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();

    /* Unmask all standard IRQs (especially IRQ0 timer, IRQ1 keyboard, IRQ2 cascade, IRQ12 mouse) */
    outb(0x21, 0x00); io_wait();
    outb(0xA1, 0x00); io_wait();
}

void idt_init(void) {
    g_idtp.limit = (uint16_t)(sizeof(idt_entry_t) * 256 - 1);
    g_idtp.base  = (uint32_t)(uintptr_t)&g_idt;

    memset(&g_idt, 0, sizeof(g_idt));
    memset(&g_irq_handlers, 0, sizeof(g_irq_handlers));

    pic_remap();

    idt_set_gate(0,  (uint32_t)isr0,  0x08, 0x8E);
    idt_set_gate(1,  (uint32_t)isr1,  0x08, 0x8E);
    idt_set_gate(2,  (uint32_t)isr2,  0x08, 0x8E);
    idt_set_gate(3,  (uint32_t)isr3,  0x08, 0x8E);
    idt_set_gate(4,  (uint32_t)isr4,  0x08, 0x8E);
    idt_set_gate(5,  (uint32_t)isr5,  0x08, 0x8E);
    idt_set_gate(6,  (uint32_t)isr6,  0x08, 0x8E);
    idt_set_gate(7,  (uint32_t)isr7,  0x08, 0x8E);
    idt_set_gate(8,  (uint32_t)isr8,  0x08, 0x8E);
    idt_set_gate(9,  (uint32_t)isr9,  0x08, 0x8E);
    idt_set_gate(10, (uint32_t)isr10, 0x08, 0x8E);
    idt_set_gate(11, (uint32_t)isr11, 0x08, 0x8E);
    idt_set_gate(12, (uint32_t)isr12, 0x08, 0x8E);
    idt_set_gate(13, (uint32_t)isr13, 0x08, 0x8E);
    idt_set_gate(14, (uint32_t)isr14, 0x08, 0x8E);
    idt_set_gate(15, (uint32_t)isr15, 0x08, 0x8E);
    idt_set_gate(16, (uint32_t)isr16, 0x08, 0x8E);
    idt_set_gate(17, (uint32_t)isr17, 0x08, 0x8E);
    idt_set_gate(18, (uint32_t)isr18, 0x08, 0x8E);
    idt_set_gate(19, (uint32_t)isr19, 0x08, 0x8E);
    idt_set_gate(20, (uint32_t)isr20, 0x08, 0x8E);
    idt_set_gate(21, (uint32_t)isr21, 0x08, 0x8E);
    idt_set_gate(22, (uint32_t)isr22, 0x08, 0x8E);
    idt_set_gate(23, (uint32_t)isr23, 0x08, 0x8E);
    idt_set_gate(24, (uint32_t)isr24, 0x08, 0x8E);
    idt_set_gate(25, (uint32_t)isr25, 0x08, 0x8E);
    idt_set_gate(26, (uint32_t)isr26, 0x08, 0x8E);
    idt_set_gate(27, (uint32_t)isr27, 0x08, 0x8E);
    idt_set_gate(28, (uint32_t)isr28, 0x08, 0x8E);
    idt_set_gate(29, (uint32_t)isr29, 0x08, 0x8E);
    idt_set_gate(30, (uint32_t)isr30, 0x08, 0x8E);
    idt_set_gate(31, (uint32_t)isr31, 0x08, 0x8E);

    idt_set_gate(32, (uint32_t)irq0,  0x08, 0x8E);
    idt_set_gate(33, (uint32_t)irq1,  0x08, 0x8E);
    idt_set_gate(34, (uint32_t)irq2,  0x08, 0x8E);
    idt_set_gate(35, (uint32_t)irq3,  0x08, 0x8E);
    idt_set_gate(36, (uint32_t)irq4,  0x08, 0x8E);
    idt_set_gate(37, (uint32_t)irq5,  0x08, 0x8E);
    idt_set_gate(38, (uint32_t)irq6,  0x08, 0x8E);
    idt_set_gate(39, (uint32_t)irq7,  0x08, 0x8E);
    idt_set_gate(40, (uint32_t)irq8,  0x08, 0x8E);
    idt_set_gate(41, (uint32_t)irq9,  0x08, 0x8E);
    idt_set_gate(42, (uint32_t)irq10, 0x08, 0x8E);
    idt_set_gate(43, (uint32_t)irq11, 0x08, 0x8E);
    idt_set_gate(44, (uint32_t)irq12, 0x08, 0x8E);
    idt_set_gate(45, (uint32_t)irq13, 0x08, 0x8E);
    idt_set_gate(46, (uint32_t)irq14, 0x08, 0x8E);
    idt_set_gate(47, (uint32_t)irq15, 0x08, 0x8E);

    idt_flush((uint32_t)(uintptr_t)&g_idtp);
}

void irq_register_handler(uint8_t irq, irq_handler_t handler) {
    if (irq < 16) {
        g_irq_handlers[irq] = handler;
    }
}

const char *idt_exception_name(uint32_t int_no) {
    if (int_no < 32) {
        return g_exc_names[int_no];
    }
    return "Unknown Interrupt";
}

uint32_t idt_get_irq_count(void) {
    return g_irq_total_count;
}

void isr_dispatch(regs_t *r) {
    if (r->int_no < 32) {
        const char *name = idt_exception_name(r->int_no);
        KLOG_CRIT("CPU", "Exception #%u (%s) at EIP=0x%08X ERR=0x%08X",
                  r->int_no, name, r->eip, r->err_code);
        /* Drop straight into GeyserOS Emergency Mode with full register diagnostics */
        emergency_enter(EMERG_CPU_EXCEPTION, name, r, true);
        return;
    }

    if (r->int_no >= 32 && r->int_no < 48) {
        uint8_t irq = (uint8_t)(r->int_no - 32);
        g_irq_total_count++;

        /* Filter spurious IRQ7 / IRQ15 */
        if (irq == 7) {
            outb(0x20, 0x0B);
            if ((inb(0x20) & 0x80) == 0) return;
        } else if (irq == 15) {
            outb(0xA0, 0x0B);
            if ((inb(0xA0) & 0x80) == 0) {
                outb(0x20, 0x20);
                return;
            }
        }

        if (g_irq_handlers[irq]) {
            g_irq_handlers[irq](r);
        }

        if (irq >= 8) {
            outb(0xA0, 0x20);
        }
        outb(0x20, 0x20);
    }
}
