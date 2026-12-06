#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
src=backups/devil-disk.img.alpha16.20261114_143506.bak
dst=build/devil-disk.img
mkdir -p build
if [ -e "$dst" ]; then
  echo "Existing $dst preserved."
  exit 0
fi
test -f "$src"
test "$(wc -c < "$src" | tr -d '[:space:]')" = 67108864
test "$(git hash-object "$src")" = 51c513d36451ab389b5b3e9bca9b478b84a2e2ce
cp -p "$src" "$dst.tmp"
mv "$dst.tmp" "$dst"
echo "Restored historical 64 MiB backup (2026-11-14); not the latest disk."
