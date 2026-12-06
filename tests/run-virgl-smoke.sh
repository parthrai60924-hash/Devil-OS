#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
# Do not rely on a fixed boot entry index as the menu evolves.
cat > build/virgl-test.conf <<'EOF'
timeout: 0
default_entry: 1
/DEVIL OS - VirGL test
    protocol: limine
    resolution: 1280x720x32
    path: boot():/boot/DEVIL.ELF
    cmdline: gpu3d-test
EOF
DEVIL_BOOT_CONFIG=build/virgl-test.conf DEVIL_ISO_OUTPUT=build/virgl-test.iso bash scripts/build-iso.sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s '-screen 0 1280x720x24' python3 tests/qemu-smoke.py build/virgl-test.iso --gpu3d
