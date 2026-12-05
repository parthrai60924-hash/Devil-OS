# DEVIL OS Alpha 0.1 — x86-64 kernel starter

Original freestanding C kernel starter for x86-64 PCs using Intel or AMD CPUs.
It is **not** the Commodore 64 KERNAL and is **not** the Linux kernel.

## What this starter does
- Boots through the Limine boot protocol (Limine is a bootloader, not the kernel).
- Prints basic diagnostics to COM1 serial.
- Identifies the CPU vendor using CPUID.
- Requests a framebuffer and paints it dark with a red header strip.
- Halts safely after initialization.

## Requirements (Ubuntu / WSL2)
```bash
sudo apt update
sudo apt install build-essential git make xorriso mtools binutils qemu-system-x86 -y
```

## Get the Limine protocol header
From the project directory:
```bash
git clone --depth=1 https://github.com/limine-bootloader/limine-protocol.git vendor/limine-protocol
cp vendor/limine-protocol/include/limine.h include/limine.h
```

## Build the kernel ELF
```bash
make
make check
```

## Build an ISO
The ISO script fetches the Limine binary release assets from the official Limine project.
Review the script before running it, and check the upstream release instructions if the
asset names have changed.
```bash
chmod +x scripts/build-iso.sh
./scripts/build-iso.sh
```

Output: `build/DEVIL-OS.iso`

## VirtualBox
1. Create a new VM named DEVIL OS.
2. Type: Linux; Version: Other Linux (64-bit).
3. Give it 2 GB RAM and 2 CPUs.
4. Attach `build/DEVIL-OS.iso` as the optical disk.
5. Start with EFI enabled for UEFI boot. The supplied ISO setup is UEFI-oriented.
6. For serial diagnostics, add a serial port: Port 1, Host Pipe or Raw File, as preferred.

Test in a VM first. Do not point this experimental OS at your Windows disk.

## Current limitations
This is a bootable kernel foundation, not a finished operating system. It does not yet
provide a physical memory allocator, paging manager, GDT/IDT setup, APIC support,
multicore scheduling, USB/NVMe drivers, filesystem, networking, or desktop.
