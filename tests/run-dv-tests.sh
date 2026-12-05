#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
cd "$ROOT"
SRCS="kernel/dv_elf.c kernel/dv_calc.c kernel/dv_ted.c"

echo "== host build + self-test (ASan/UBSan) =="
clang -std=c11 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined \
  -Ikernel -o "$T/selftest" tests/dv_selftest.c $SRCS
"$T/selftest"

echo "== freestanding x86-64 compile check (no SSE, no libc) =="
NM="$(command -v llvm-nm || command -v nm)"
for s in $SRCS; do
  obj="$T/$(basename "$s").o"
  clang -target x86_64-unknown-none-elf -std=c11 -O2 -ffreestanding -fno-stack-protector \
    -mno-red-zone -mno-sse -mno-mmx -Wall -Wextra -Ikernel -c "$s" -o "$obj"
  if und=$("$NM" -u "$obj" 2>/dev/null); then
    if [ -n "$und" ]; then echo "FAIL: $s needs external symbols:"; echo "$und"; exit 1; fi
    echo "ok: $s (no undefined symbols)"
  else
    echo "ok: $s compiled (nm could not read ELF object; symbol check skipped)"
  fi
done
echo "ALL DV TESTS PASSED"
