#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/driver-components-test.c kernel/usb_boot_input.c kernel/thermal_decode.c -o "$tmp/test"
"$tmp/test"
echo "Driver component tests passed (not hardware tests)."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/usb-desktop-test.c kernel/usb_hid_boot.c kernel/usb_desktop_input.c kernel/usb_boot_input.c -o "$tmp/usb-test"
"$tmp/usb-test"
echo "USB boot endpoint and desktop report tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-s5-test.c kernel/acpi_s5.c -o "$tmp/acpi-test"
"$tmp/acpi-test"
echo "ACPI static S5 parser tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/touchpad-test.c kernel/touchpad.c -o "$tmp/touchpad-test"
"$tmp/touchpad-test"
echo "Synaptics packet decoder tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-scan-test.c kernel/wifi_scan.c -o "$tmp/wifi-test"
"$tmp/wifi-test"
echo "802.11 scan parser tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-station-test.c kernel/wifi_station.c kernel/wifi_crypto.c kernel/wifi_scan.c -o "$tmp/wifi-station-test"
"$tmp/wifi-station-test"
echo "802.11 station and WPA2 key component tests passed."
