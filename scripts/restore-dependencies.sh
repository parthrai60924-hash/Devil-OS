#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p vendor
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
version=v12.11.3
digest=1bd3116e73f58024abd4b288e6045aa5b2b74a3be5326820c7b06a0a9a6d30e6
if [ ! -f vendor/limine-binary/.devil-version ] || [ "$(cat vendor/limine-binary/.devil-version)" != "$version" ]; then
  if [ -e vendor/limine-binary ]; then
    echo "Existing Limine directory is not managed by this script; move it aside first." >&2
    exit 1
  fi
  curl --fail --location --retry 3 "https://github.com/Limine-Bootloader/Limine/releases/download/$version/limine-binary.tar.gz" -o "$tmp/limine.tar.gz"
  if command -v sha256sum >/dev/null; then
    actual=$(sha256sum "$tmp/limine.tar.gz" | awk '{print $1}')
  else
    actual=$(shasum -a 256 "$tmp/limine.tar.gz" | awk '{print $1}')
  fi
  [ "$actual" = "$digest" ] || { echo "Limine checksum mismatch" >&2; exit 1; }
  tar -xzf "$tmp/limine.tar.gz" -C "$tmp"
  for f in limine.c limine-bios.sys limine-bios-cd.bin limine-uefi-cd.bin BOOTX64.EFI; do
    test -f "$tmp/limine-binary/$f"
  done
  mv "$tmp/limine-binary" vendor/limine-binary
  printf '%s\n' "$version" > vendor/limine-binary/.devil-version
fi
make -C vendor/limine-binary
protocol=877c2d4c50e170575f8b8e7fbf7b8fa89b1dc157
if [ ! -d vendor/limine-protocol ]; then
  git init -q "$tmp/protocol"
  git -C "$tmp/protocol" fetch --depth=1 https://github.com/Limine-Bootloader/limine-protocol.git "$protocol"
  git -C "$tmp/protocol" checkout --detach FETCH_HEAD
  mv "$tmp/protocol" vendor/limine-protocol
fi
test "$(git -C vendor/limine-protocol rev-parse HEAD)" = "$protocol"
# Keep the original kernel's checked-in header; do not silently change its ABI.
test -f include/limine.h
echo "Pinned Limine dependencies ready."
