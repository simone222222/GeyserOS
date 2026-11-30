# ============================================================================
# GeyserOS Makefile
# Builds:
#   - build/geyseros.bin  (Multiboot1 32-bit x86 ELF kernel with VBE + BGA)
#   - build/geyseros.iso  (Bootable GRUB2 VBE ISO image)
# ============================================================================

# Auto-detect i686-elf cross-compiler or fallback to host gcc/binutils (-m32)
ifneq ($(shell which i686-elf-gcc 2>/dev/null),)
    CC           := i686-elf-gcc
    LD           := i686-elf-ld
    AS           := i686-elf-as
    CFLAGS_ARCH  :=
    LDFLAGS_ARCH :=
    ASFLAGS      :=
else
    CC           := gcc
    LD           := ld
    AS           := as
    CFLAGS_ARCH  := -m32 -fno-pie
    LDFLAGS_ARCH := -m elf_i386
    ASFLAGS      := --32
endif

# Auto-detect grub-mkrescue / grub2-mkrescue and QEMU binary
GRUB_MKRESCUE := $(shell which grub-mkrescue 2>/dev/null || which grub2-mkrescue 2>/dev/null || echo grub-mkrescue)
QEMU          := $(shell which qemu-system-i386 2>/dev/null || which qemu-system-x86_64 2>/dev/null || echo qemu-system-i386)

# Suppress RWX segment warning on newer GNU ld (>= 2.39) if supported
LD_NOWARN_RWX := $(shell $(LD) --help 2>/dev/null | grep -q no-warn-rwx-segments && echo --no-warn-rwx-segments)

CFLAGS := $(CFLAGS_ARCH) -std=gnu99 -O2 -Wall -Wextra \
          -ffreestanding -nostdlib -nostdinc -fno-builtin \
          -fno-strict-aliasing -fno-pic -fno-stack-protector \
          -fno-asynchronous-unwind-tables -fno-unwind-tables \
          -mno-sse -mno-sse2 -mno-mmx -mno-80387 \
          -Iinclude

LDFLAGS := $(LDFLAGS_ARCH) -nostdlib -z max-page-size=0x1000 $(LD_NOWARN_RWX) -T boot/linker.ld

BUILD_DIR := build
ISO_DIR   := $(BUILD_DIR)/isodir
KERNEL    := $(BUILD_DIR)/geyseros.bin
ISO       := $(BUILD_DIR)/geyseros.iso
IMG65     := $(BUILD_DIR)/geyseros-65mb.img

ASM_SRCS := \
    boot/boot.s \
    boot/interrupts.s

C_SRCS := \
    src/lib/string.c \
    src/kernel/gdt.c \
    src/kernel/idt.c \
    src/kernel/timer.c \
    src/kernel/memory.c \
    src/kernel/log.c \
    src/kernel/cpu.c \
    src/kernel/emergency.c \
    src/kernel/kernel.c \
    src/drivers/serial.c \
    src/drivers/pci.c \
    src/drivers/vga_text.c \
    src/drivers/font8x16.c \
    src/drivers/vbe.c \
    src/drivers/keyboard.c \
    src/drivers/mouse.c \
    src/fs/fs.c \
    src/shell/gysh.c \
    src/gui/startup.c \
    src/gui/wm.c \
    src/apps/app_notepad.c \
    src/apps/app_paint.c \
    src/apps/app_explorer.c \
    src/apps/app_settings.c \
    src/apps/app_log.c \
    src/apps/app_terminal.c

ASM_OBJS := $(patsubst %.s,$(BUILD_DIR)/%.o,$(ASM_SRCS))
C_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SRCS))
OBJS     := $(ASM_OBJS) $(C_OBJS)

.PHONY: all kernel iso img65 run run-kernel run-emergency clean

all: iso

kernel: $(KERNEL)

$(BUILD_DIR)/%.o: %.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL): $(OBJS) boot/linker.ld
	@mkdir -p $(BUILD_DIR)
	$(LD) $(LDFLAGS) -o $@ $(OBJS)
	@if command -v grub-file >/dev/null 2>&1; then \
		grub-file --is-x86-multiboot $@ && echo "[OK] Valid Multiboot1 x86 kernel: $@"; \
	fi

iso: $(ISO)

$(ISO): $(KERNEL) boot/grub/grub.cfg
	@mkdir -p $(ISO_DIR)/boot/grub
	cp $(KERNEL) $(ISO_DIR)/boot/geyseros.bin
	cp boot/grub/grub.cfg $(ISO_DIR)/boot/grub/grub.cfg
	$(GRUB_MKRESCUE) -o $(ISO) $(ISO_DIR)
	@echo "[OK] Built bootable ISO: $(ISO)"

# Optional 65 MB disk image container
img65: $(ISO)
	dd if=/dev/zero of=$(IMG65) bs=1M count=65
	dd if=$(ISO) of=$(IMG65) conv=notrunc
	@echo "[OK] Built 65 MB GeyserOS image: $(IMG65)"

# Boot full GRUB + VBE ISO in QEMU (65 MB RAM profile + serial log on stdio)
run: $(ISO)
	$(QEMU) -cdrom $(ISO) -m 65M -vga std -serial stdio

# Boot ELF kernel directly in QEMU without needing grub-mkrescue/xorriso (uses BGA VBE driver)
run-kernel: $(KERNEL)
	$(QEMU) -kernel $(KERNEL) -m 65M -vga std -serial stdio

# Boot directly into GeyserOS Emergency Mode (gysh recovery console)
run-emergency: $(KERNEL)
	$(QEMU) -kernel $(KERNEL) -append "emergency" -m 65M -vga std -serial stdio

clean:
	rm -rf $(BUILD_DIR)
