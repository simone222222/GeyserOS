# GeyserOS

A **65 MB 32-bit x86 Protected-Mode Operating System** written from scratch in freestanding C and x86 assembly.

GeyserOS features a double-buffered **VBE** linear framebuffer graphics engine, an animated **Startup** splash sequence, an overlapping windowed **Desktop** with **Start Menu** and taskbar, built-in graphical applications (**Notepad**, **Paint**, **File Explorer**, **Settings**, **System Log**, and **`gysh` Terminal**), the **`gysh`** custom shell, a hierarchical in-memory filesystem (**GeyserFS**), structured **Kernel & Serial Logging**, and an interactive **Emergency Mode**.

---

## Features

- **VBE Graphics Driver (`src/drivers/vbe.c`)**
  - Supports Multiboot1 VESA VBE 2.0/3.0 linear framebuffers (`1024x768x32`, `800x600x32`, 24/32 BPP), legacy VBE ModeInfo tables, **and** direct Bochs/QEMU/VirtualBox VBE DISPI (`BGA`) mode programming (allowing runtime resolution switching in **Settings** and direct `qemu -kernel` booting without GRUB).
  - Cached RAM backbuffer with clipping, alpha blending, gradients, shapes, RLE image blitting, and a full `8x16` bitmap font.
- **Startup Screen (`src/gui/startup.c`)**
  - Animated GeyserOS emblem, real-time boot stage progress bar, live kernel log tail preview, and `[F8]` / `[E]` hotkey to boot straight into **Emergency Mode**.
- **Desktop & Start Menu (`src/gui/wm.c`)**
  - Pre-cached multi-theme desktop wallpapers, desktop launcher icons, Z-ordered draggable windows with minimize/maximize/close controls, taskbar window switcher, CMOS RTC clock, live `LOG` counter pill, and the **Geyser Start Menu**.
- **Built-in Desktop Applications (`src/apps/`)**
  - **Notepad**: Multi-line text & config editor with line numbers, cursor navigation, editable path bar, `Ctrl+S` saving, and direct integration with GeyserFS.
  - **Paint**: `420x260` pixel studio with `Pen`, `Line`, `Rect`, `Box`, `Circle`, iterative `Fill` bucket, `Eraser`, `Pick` eyedropper, `1x`/`3x`/`6x` brush sizes, 16-color palette, and compact RLE32 `.gimg` file loading/saving.
  - **File Explorer**: Navigate GeyserFS directories, quick-access places sidebar, create/delete files & folders, and click files to open `.txt`/`.conf`/`.log` in **Notepad** or `.gimg` artwork in **Paint**.
  - **Settings**: 4-tab control center for Wallpaper & Accent Themes, Mouse speed & cursor style, VBE Display resolution switching & FPS counter, 65 MB System/CPU/Heap telemetry, and Log/Emergency controls.
  - **System Log**: Real-time viewer for the structured kernel log ring buffer (`DEBUG`, `INFO`, `OK`, `WARN`, `ERROR`, `CRIT`), level filtering, auto-scroll, and `/logs/kernel.log` export.
  - **`gysh` Terminal**: Graphical terminal emulator window running `gysh` on the Desktop.
- **Custom Shell — `gysh` (`src/shell/gysh.c`)**
  - Shared by both the Desktop Terminal app and Emergency Mode.
  - Includes tab completion, command history (`Up`/`Down`), environment variables (`env`, `export`, `unset`, `$VAR`), filesystem commands (`ls`, `cd`, `pwd`, `cat`, `touch`, `mkdir`, `write`, `append`, `cp`, `mv`, `rm`, `stat`, `fsck`), hardware & kernel tools (`gyfetch`, `uname`, `cpuinfo`, `lspci`, `vbeinfo`, `mem`, `ps`, `date`, `uptime`, `dmesg`, `log`), GUI app launching (`open notepad /etc/geyser.conf`), and session/power controls (`emergency`, `gui`, `panic`, `reboot`, `shutdown`).
- **Emergency Mode (`src/kernel/emergency.c`)**
  - Enter via GRUB menu (`GeyserOS (Emergency Mode)`), pressing `F8`/`E` during Startup, clicking **Start -> Emergency Mode**, pressing `F12` / `Ctrl+Alt+E` on the Desktop, running `emergency` in `gysh`, or automatically upon any CPU hardware exception (`#PF`, `#GP`, `#UD`, `#DE`, etc.) or `kernel_panic()`.
  - Displays reason & CPU fault register dump (`EIP`, `EFLAGS`, `CR2`, general registers) or subsystem health checks, recent kernel logs, and drops into interactive `gysh` recovery (with full `80x25` VGA text fallback at `0xB8000` if VBE is unavailable). For non-fatal sessions, type `gui` to return cleanly to your Desktop!

---

## Building & Running Yourself

### 1. Prerequisites (Debian / Ubuntu / WSL)

```bash
sudo apt update
sudo apt install build-essential binutils grub-pc-bin grub-common xorriso mtools qemu-system-x86
```

*(Note: GeyserOS is completely freestanding with its own headers in `include/`, so `gcc-multilib` is not even required on x86_64 Linux, and an `i686-elf-gcc` cross-compiler is also auto-detected if installed.)*

### 2. Build Bootable ISO & Run in QEMU

```bash
# Build build/geyseros.bin + build/geyseros.iso
make

# Boot the ISO in QEMU (65 MB RAM + COM1 serial logs in terminal)
make run
```

### 3. Alternative Targets

```bash
# Build & boot kernel directly in QEMU (no grub-mkrescue / xorriso needed!)
make run-kernel

# Boot directly into Emergency Mode (gysh recovery console)
make run-emergency

# Create a 65 MB raw disk image (build/geyseros-65mb.img)
make img65

# Clean build artifacts
make clean
```

---

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `F8` or `E` (during Startup) | Enter **Emergency Mode** |
| `Space` / `Enter` (during Startup) | Skip boot splash animation |
| `Super` (Windows key) or `Alt+S` | Toggle **Start Menu** |
| `Ctrl+Alt+T` | Open **`gysh` Terminal** window |
| `F12` or `Ctrl+Alt+E` | Switch into **Emergency Mode** (type `gui` to resume Desktop) |
| `Ctrl+S` (in Notepad / Paint) | Save active file to **GeyserFS** |
| `Tab` / `Up` / `Down` (in `gysh`) | Command/path auto-complete & command history |
