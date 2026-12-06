#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/driver-components-test.c kernel/usb_boot_input.c kernel/thermal_decode.c -o "$tmp/test"
"$tmp/test"
echo "Driver component tests passed (not hardware tests)."
