#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/restore-dependencies.sh
bash scripts/restore-disk.sh
command -v xorriso >/dev/null
make CC="${DEVIL_CC:-clang}" LD="${DEVIL_LD:-ld.lld}" READELF="${DEVIL_READELF:-llvm-readelf}"
limine=vendor/limine-binary
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/boot/limine" "$stage/EFI/BOOT"
cp build/DEVIL.ELF "$stage/boot/"
cp boot/limine.conf "$stage/boot/limine/"
for f in limine-bios.sys limine-bios-cd.bin limine-uefi-cd.bin; do
  cp "$limine/$f" "$stage/boot/limine/"
done
cp "$limine/BOOTX64.EFI" "$stage/EFI/BOOT/"
xorriso -as mkisofs -R -r -J \
  -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table \
  -append_partition 2 0xef "$stage/boot/limine/limine-uefi-cd.bin" -appended_part_as_gpt \
  -eltorito-alt-boot -e '--interval:appended_partition_2:all::' -no-emul-boot "$stage" -o build/DEVIL-OS.iso.tmp
"$limine/limine" bios-install build/DEVIL-OS.iso.tmp
mv build/DEVIL-OS.iso.tmp build/DEVIL-OS.iso
echo "ISO created: build/DEVIL-OS.iso"
