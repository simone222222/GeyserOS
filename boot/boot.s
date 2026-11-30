.code32

/* Multiboot 1 Header with VBE Linear Framebuffer Request */
.set MB_ALIGN,     (1 << 0)
.set MB_MEMINFO,   (1 << 1)
.set MB_VIDEOMODE, (1 << 2)
.set MB_FLAGS,     (MB_ALIGN | MB_MEMINFO | MB_VIDEOMODE)
.set MB_MAGIC,     0x1BADB002
.set MB_CHECKSUM,  (-(MB_MAGIC + MB_FLAGS)) & 0xFFFFFFFF

.section .multiboot, "a"
.align 4
    .long MB_MAGIC
    .long MB_FLAGS
    .long MB_CHECKSUM
    /* Address fields (unused when ELF format is loaded, bit 16 = 0) */
    .long 0
    .long 0
    .long 0
    .long 0
    .long 0
    /* VBE Video Mode Request: linear graphics, 1024x768x32 */
    .long 0
    .long 1024
    .long 768
    .long 32

.section .bss
.align 16
stack_bottom:
    .skip 65536
stack_top:

.section .text
.global _start
.global gdt_flush
.global idt_flush
.extern kernel_main

_start:
    cli
    cld
    movl $stack_top, %esp
    xorl %ebp, %ebp

    /* Initialize x87 FPU cleanly */
    movl %cr0, %ecx
    andl $0xFFFFFFFB, %ecx
    orl  $0x00000002, %ecx
    movl %ecx, %cr0
    fninit

    /* Push (magic, multiboot_info_t *) for cdecl kernel_main(magic, mbi) */
    pushl %ebx
    pushl %eax
    call kernel_main

.hang:
    cli
    hlt
    jmp .hang

gdt_flush:
    movl 4(%esp), %eax
    lgdt (%eax)
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss
    ljmp $0x08, $.gdt_cs_done
.gdt_cs_done:
    ret

idt_flush:
    movl 4(%esp), %eax
    lidt (%eax)
    ret

.section .note.GNU-stack,"",@progbits
