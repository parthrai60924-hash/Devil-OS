#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/restore-dependencies.sh
bash scripts/restore-disk.sh
command -v xorriso >/dev/null
make WITH_AMD_FW="${DEVIL_WITH_AMD_FIRMWARE:-0}" CC="${DEVIL_CC:-clang}" LD="${DEVIL_LD:-ld.lld}" READELF="${DEVIL_READELF:-llvm-readelf}"
limine=vendor/limine-binary
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/boot/limine" "$stage/EFI/BOOT"
cp build/DEVIL.ELF "$stage/boot/"
if [[ "${DEVIL_WITH_AMD_FIRMWARE:-0}" == 1 ]]; then
  mkdir -p "$stage/boot/firmware/amdgpu"
  cp build/generated/LICENSE.amdgpu "$stage/boot/firmware/amdgpu/"
fi
if [[ "${DEVIL_WITH_NVIDIA_FIRMWARE:-0}" == 1 ]]; then
  python3 scripts/fetch-nvidia-firmware.py "$stage/boot/firmware"
fi
cp "${DEVIL_BOOT_CONFIG:-boot/limine.conf}" "$stage/boot/limine/limine.conf"
output="${DEVIL_ISO_OUTPUT:-build/DEVIL-OS.iso}"
mkdir -p "$(dirname "$output")"
for f in limine-bios.sys limine-bios-cd.bin limine-uefi-cd.bin; do
  cp "$limine/$f" "$stage/boot/limine/"
done
cp "$limine/BOOTX64.EFI" "$stage/EFI/BOOT/"
xorriso -as mkisofs -R -r -J \
  -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table \
  -append_partition 2 0xef "$stage/boot/limine/limine-uefi-cd.bin" -appended_part_as_gpt \
  -eltorito-alt-boot -e '--interval:appended_partition_2:all::' -no-emul-boot "$stage" -o "$output.tmp"
"$limine/limine" bios-install "$output.tmp"
mv "$output.tmp" "$output"
echo "ISO created: $output"
