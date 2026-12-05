
#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

LIMINE="vendor/limine-binary"

command -v xorriso >/dev/null || {
    echo "ERROR: xorriso is not installed."
    exit 1
}

command -v gmake >/dev/null || {
    echo "ERROR: gmake is not installed."
    exit 1
}

# Build the kernel using the existing Makefile.
gmake

# Verify the existing Limine files.
for f in limine-bios.sys limine-bios-cd.bin limine-uefi-cd.bin BOOTX64.EFI; do
    if [ ! -f "$LIMINE/$f" ]; then
        echo "ERROR: Missing $LIMINE/$f"
        exit 1
    fi
done

# Recreate the ISO staging directory.
rm -rf iso_root
mkdir -p iso_root/boot/limine
mkdir -p iso_root/EFI/BOOT

# Copy the kernel and Limine configuration.
cp build/DEVIL.ELF iso_root/boot/DEVIL.ELF
cp boot/limine.conf iso_root/boot/limine/limine.conf

# Copy Limine boot files.
cp "$LIMINE/limine-bios.sys" iso_root/boot/limine/
cp "$LIMINE/limine-bios-cd.bin" iso_root/boot/limine/
cp "$LIMINE/limine-uefi-cd.bin" iso_root/boot/limine/
cp "$LIMINE/BOOTX64.EFI" iso_root/EFI/BOOT/

# Create the bootable ISO.
xorriso -as mkisofs \
    -R -r -J \
    -b boot/limine/limine-bios-cd.bin \
    -no-emul-boot -boot-load-size 4 -boot-info-table \
    --efi-boot boot/limine/limine-uefi-cd.bin \
    -efi-boot-part --efi-boot-image --protective-msdos-label \
    iso_root -o build/DEVIL-OS.iso

# Install Limine BIOS boot code.
"$LIMINE/limine" bios-install build/DEVIL-OS.iso

echo ""
echo "DEVIL OS ISO created successfully:"
echo "$ROOT/build/DEVIL-OS.iso"
