#!/usr/bin/env bash
set -euo pipefail

echo "=== Checking GeyserOS Build Dependencies ==="

check_tool() {
    local name="$1"
    local hint="$2"
    if command -v "$name" >/dev/null 2>&1; then
        echo "  [OK]   $name -> $(command -v "$name")"
    else
        echo "  [MISS] $name ($hint)"
    fi
}

if command -v i686-elf-gcc >/dev/null 2>&1; then
    check_tool i686-elf-gcc "Cross-compiler"
    check_tool i686-elf-ld  "Cross-linker"
    check_tool i686-elf-as  "Cross-assembler"
else
    check_tool gcc "Debian/Ubuntu: sudo apt install build-essential"
    check_tool ld  "Debian/Ubuntu: sudo apt install binutils"
    check_tool as  "Debian/Ubuntu: sudo apt install binutils"
fi

check_tool grub-mkrescue "Debian/Ubuntu: sudo apt install grub-pc-bin grub-common mtools"
check_tool xorriso       "Debian/Ubuntu: sudo apt install xorriso"
check_tool qemu-system-i386 "Debian/Ubuntu: sudo apt install qemu-system-x86"

echo ""
echo "Tip: Even without grub-mkrescue/xorriso, you can build & boot directly via:"
echo "     make kernel && make run-kernel"
