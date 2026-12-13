#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/gfx-hardware-test.c -o "$tmp/gfx-hardware-test"
"$tmp/gfx-hardware-test"
echo "VirGL hardware API bridge mock tests passed."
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
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-aes-test.c kernel/wifi_aes.c kernel/wifi_crypto.c -o "$tmp/wifi-aes-test"
"$tmp/wifi-aes-test"
echo "RFC 3394 and RFC 3610 AES component known-answer tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-wpa2-test.c kernel/wifi_wpa2.c kernel/wifi_crypto.c kernel/wifi_aes.c -o "$tmp/wpa2-test"
"$tmp/wpa2-test"
echo "Synthetic WPA2 initial four-way exchange tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-ccmp-test.c kernel/wifi_link.c kernel/wifi_ccmp.c kernel/wifi_aes.c kernel/wifi_crypto.c kernel/wifi_frag.c -o "$tmp/ccmp-test"
"$tmp/ccmp-test"
echo "Synthetic CCMP station data-path and replay tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/random-test.c kernel/random.c -o "$tmp/random-test"
"$tmp/random-test"
echo "Random source retry and fail-closed tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-test.c kernel/ar9285_eeprom.c -o "$tmp/ar9285-test"
"$tmp/ar9285-test"
echo "AR9285 revision and EEPROM fixture tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-dma-test.c kernel/ar9285_dma.c -o "$tmp/ar9285-dma-test"
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-reset-test.c kernel/ar9285_reset.c -o "$tmp/ar9285-reset-test"
"$tmp/ar9285-reset-test"
"$tmp/ar9285-dma-test"
echo "AR9285 channel math and descriptor fixture tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-sae-test.c kernel/wifi_sae_keys.c kernel/wifi_sha256.c kernel/wifi_aes.c kernel/wifi_crypto.c -o "$tmp/sae-test"
"$tmp/sae-test"
echo "SHA256, AES-CMAC and SAE group-19 key component tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-pmf-test.c kernel/wifi_pmf.c kernel/wifi_aes.c kernel/wifi_crypto.c -o "$tmp/pmf-test"
"$tmp/pmf-test"
echo "BIP-CMAC group management frame integrity and replay tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-p256-validate-test.c kernel/wifi_p256_validate.c -o "$tmp/p256-validate-test"
"$tmp/p256-validate-test"
echo "P-256 public point and SAE scalar validation tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-sae-openssl-test.c kernel/wifi_sae_session.c kernel/wifi_sae_keys.c kernel/wifi_sha256.c kernel/wifi_p256_validate.c kernel/wifi_crypto.c -lcrypto -o "$tmp/sae-exchange-test"
"$tmp/sae-exchange-test"
echo "Host-only group-19 SAE commit/confirm exchange and wrong-password rejection passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-wpa3-test.c kernel/wifi_wpa3.c kernel/wifi_sae_session.c kernel/wifi_sae_keys.c kernel/wifi_sha256.c kernel/wifi_p256_validate.c kernel/wifi_crypto.c kernel/wifi_aes.c kernel/wifi_pmf.c kernel/random.c -o "$tmp/wpa3-test"
"$tmp/wpa3-test"
echo "Synthetic SAE EAPOL initial key exchange and IGTK installation tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-wpa3-link-test.c kernel/wifi_wpa3_link.c kernel/wifi_link.c kernel/wifi_ccmp.c kernel/wifi_wpa3.c kernel/wifi_sae_session.c kernel/wifi_sae_keys.c kernel/wifi_sha256.c kernel/wifi_p256_validate.c kernel/wifi_crypto.c kernel/wifi_aes.c kernel/wifi_pmf.c kernel/random.c kernel/wifi_frag.c -o "$tmp/wpa3-link-test"
"$tmp/wpa3-link-test"
echo "Synthetic WPA3 protected link activation and authenticated disconnect tests passed."
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-p256-native-test.c kernel/wifi_p256.c kernel/wifi_p256_validate.c kernel/wifi_crypto.c -lcrypto -o "$tmp/p256-native-test"
"$tmp/p256-native-test"
echo "Native P-256 scalar multiplication, point addition, decompression and order arithmetic reference tests passed."
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-sae-native-test.c kernel/wifi_sae_native.c kernel/wifi_sae_h2e.c kernel/wifi_sae_session.c kernel/wifi_sae_keys.c kernel/wifi_p256.c kernel/wifi_p256_validate.c kernel/wifi_sha256.c kernel/wifi_crypto.c -lcrypto -o "$tmp/sae-native-test"
"$tmp/sae-native-test"
echo "Native SAE legacy group-19 exchange against OpenSSL reference, wrong-password and entropy failure tests passed."
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-sae-h2e-test.c kernel/wifi_sae_h2e.c kernel/wifi_p256.c kernel/wifi_p256_validate.c kernel/wifi_sha256.c kernel/wifi_crypto.c -o "$tmp/sae-h2e-test"
"$tmp/sae-h2e-test"
echo "Native SAE H2E mapping and MAC binding component tests passed."
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-sae-auth-test.c kernel/wifi_sae_auth.c kernel/wifi_sae_native.c kernel/wifi_sae_h2e.c kernel/wifi_sae_session.c kernel/wifi_sae_keys.c kernel/wifi_p256.c kernel/wifi_p256_validate.c kernel/wifi_sha256.c kernel/wifi_crypto.c -lcrypto -o "$tmp/sae-auth-test"
"$tmp/sae-auth-test"
echo "Native legacy and H2E authentication body exchange, token and bounded retry tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/gpu3d-test.c kernel/gpu3d_protocol.c -o "$tmp/gpu3d-test"
"$tmp/gpu3d-test"
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/test_p256.c kernel/p256.c -o "$tmp/p256-reference-test"
"$tmp/p256-reference-test"
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-wpa3-rekey-test.c kernel/wifi_wpa3_rekey.c kernel/wifi_sa_query.c kernel/wifi_wpa3_link.c kernel/wifi_link.c kernel/wifi_ccmp.c kernel/wifi_wpa3.c kernel/wifi_sae_session.c kernel/wifi_sae_keys.c kernel/wifi_sha256.c kernel/wifi_p256_validate.c kernel/wifi_crypto.c kernel/wifi_aes.c kernel/wifi_pmf.c kernel/random.c -lcrypto kernel/wifi_frag.c -o "$tmp/wpa3-rekey-test"
"$tmp/wpa3-rekey-test"
echo "WPA3 group rekey and protected SA Query component tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-aml-sleep-test.c kernel/aml.c kernel/acpi_sleep.c -o "$tmp/acpi-aml-sleep-test"
"$tmp/acpi-aml-sleep-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-power-sleep-test.c kernel/acpi_ap_restart.c kernel/acpi_s3_transaction.c kernel/acpi_resume.c kernel/acpi_s3.c kernel/acpi_s3_wake.S kernel/acpi_power.c kernel/acpi_sleep.c kernel/acpi_s5.c kernel/aml.c kernel/acpi_cppc.c kernel/acpi_pcc.c -o "$tmp/acpi-power-sleep-test"
"$tmp/acpi-power-sleep-test"
echo "ACPI optional _PTS/_WAK methods bracket mock sleep callbacks and fail closed."


clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-aml-sleep-test.c kernel/aml.c kernel/acpi_sleep.c -o "$tmp/acpi-aml-sleep-test"
"$tmp/acpi-aml-sleep-test"
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-wpa3-pairwise-test.c kernel/wifi_wpa3_pairwise.c kernel/wifi_wpa3_link.c kernel/wifi_link.c kernel/wifi_ccmp.c kernel/wifi_wpa3.c kernel/wifi_sae_session.c kernel/wifi_sae_keys.c kernel/wifi_sha256.c kernel/wifi_p256_validate.c kernel/wifi_crypto.c kernel/wifi_aes.c kernel/wifi_pmf.c kernel/random.c -lcrypto kernel/wifi_frag.c -o "$tmp/wpa3-pairwise-test"
"$tmp/wpa3-pairwise-test"
echo "WPA3 pairwise rekey and duplicate handshake replay-counter preservation tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-s3-test.c kernel/acpi_s3.c kernel/acpi_s3_wake.S kernel/aml.c -o "$tmp/acpi-s3-test"
"$tmp/acpi-s3-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-wpa3-station-test.c kernel/wifi_wpa3_station.c kernel/wifi_scan.c kernel/wifi_sae_auth.c kernel/wifi_sae_native.c kernel/wifi_sae_h2e.c kernel/wifi_p256.c kernel/wifi_wpa3_link.c kernel/wifi_link.c kernel/wifi_ccmp.c kernel/wifi_wpa3.c kernel/wifi_sae_session.c kernel/wifi_sae_keys.c kernel/wifi_sha256.c kernel/wifi_p256_validate.c kernel/wifi_crypto.c kernel/wifi_aes.c kernel/wifi_pmf.c -lcrypto kernel/wifi_frag.c -o "$tmp/wpa3-station-test"
"$tmp/wpa3-station-test"
echo "Synthetic native H2E WPA3 station authentication, association and EAPOL frame integration tests passed."
clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-ccmp-qos-test.c kernel/wifi_link.c kernel/wifi_ccmp.c kernel/wifi_aes.c kernel/wifi_crypto.c kernel/wifi_frag.c -o "$tmp/ccmp-qos-test"
"$tmp/ccmp-qos-test"
echo "QoS CCMP receive, per-TID replay and independent known-answer tests passed."
clang -O1 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-mgr-test.c kernel/wifi_mgr.c kernel/wifi_wpa3_station.c kernel/wifi_scan.c kernel/wifi_sae_auth.c kernel/wifi_sae_native.c kernel/wifi_sae_h2e.c kernel/wifi_p256.c kernel/wifi_wpa3_link.c kernel/wifi_link.c kernel/wifi_ccmp.c kernel/wifi_wpa3.c kernel/wifi_sae_session.c kernel/wifi_sae_keys.c kernel/wifi_sha256.c kernel/wifi_p256_validate.c kernel/wifi_crypto.c kernel/wifi_aes.c kernel/wifi_pmf.c kernel/wifi_wpa3_rekey.c kernel/wifi_wpa3_pairwise.c kernel/wifi_sa_query.c -lcrypto kernel/wifi_frag.c kernel/wifi_amsdu_crypto.c kernel/wifi_amsdu.c -o "$tmp/wifi-mgr-test"
"$tmp/wifi-mgr-test"
echo "WPA3 connection manager simulated-AP tests (retransmission, M4 retry, SA Query, rekey, deauth, timeouts) passed. No radio."

clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/xhci-test.c -o "$tmp/xhci-test"
"$tmp/xhci-test"
echo "xHCI ring, device routing, periodic transfers, stall recovery and slot cleanup tests passed."
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=undefined -Ikernel tests/acpi-resume-test.c kernel/acpi_resume.c kernel/acpi_cpu_context.S -o "$tmp/acpi-resume-test"
"$tmp/acpi-resume-test"
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/aml-extra-test.c kernel/aml.c -o "$tmp/aml-extra-test"
"$tmp/aml-extra-test"
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/soft3d-test.c kernel/soft3d.c -o "$tmp/soft3d-test"
"$tmp/soft3d-test"
echo "Native CPU triangle rasterizer, vertex/fragment callback, texture and depth tests passed."
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/gfx-api-test.c kernel/gfx_api.c kernel/soft3d.c kernel/gpu_inventory.c -o "$tmp/gfx-api-test"
"$tmp/gfx-api-test"
echo "Native immediate and recorded graphics API equivalence and GPU vendor classification tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/aml-scope-test.c kernel/aml.c -o "$tmp/aml-scope-test"
"$tmp/aml-scope-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/aml-region-test.c kernel/aml.c -o "$tmp/aml-region-test"
"$tmp/aml-region-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -DCPU_POWER_TEST -Ikernel tests/cpu-power-test.c kernel/cpu_power.c kernel/thermal_decode.c -o "$tmp/cpu-power-test"
"$tmp/cpu-power-test"
echo "AMD/Intel CPU feature detection, guarded counter and CPPC policy fixtures passed (not hardware tests)."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-s3-transaction-test.c kernel/acpi_s3_transaction.c kernel/acpi_ap_restart.c kernel/acpi_s3.c kernel/acpi_s3_wake.S kernel/acpi_resume.c -o "$tmp/acpi-s3-transaction-test"
"$tmp/acpi-s3-transaction-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/usb-block-test.c kernel/block_device.c -o "$tmp/usb-block-test"
"$tmp/usb-block-test"
echo "USB read-only block backend and stale mount rejection tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-cppc-test.c kernel/acpi_cppc.c kernel/acpi_pcc.c kernel/aml.c -o "$tmp/acpi-cppc-test"
"$tmp/acpi-cppc-test"
echo "ACPI direct shared-memory CPPC descriptor and performance-limit tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -pthread -Ikernel tests/smp-work-test.c kernel/smp_work.c -o "$tmp/smp-work-test"
"$tmp/smp-work-test"
echo "Concurrent SMP bounded work scheduler tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-pcc-test.c kernel/acpi_pcc.c kernel/acpi_cppc.c -o "$tmp/acpi-pcc-test"
"$tmp/acpi-pcc-test"
echo "ACPI PCC generic channel ownership, timing and CPPC transport tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/smp-preempt-test.c kernel/smp_preempt.c -o "$tmp/smp-preempt-test"
"$tmp/smp-preempt-test"
echo "AP preemptive scheduler frame, rotation and retirement tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/smp-migrate-test.c kernel/smp_migrate.c -o "$tmp/smp-migrate-test"
"$tmp/smp-migrate-test"
echo "SMP migration ownership and retired stack tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-ap-restart-test.c kernel/acpi_ap_restart.c kernel/acpi_s3.c kernel/acpi_s3_wake.S -o "$tmp/acpi-ap-restart-test"
"$tmp/acpi-ap-restart-test"
echo "AP restart trampoline and fail-closed recovery sequencing tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/acpi-pcc-extended-test.c kernel/acpi_pcc.c -o "$tmp/acpi-pcc-extended-test"
"$tmp/acpi-pcc-extended-test"
echo "PCC Type 3–5 transport and ownership tests passed."

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-cal-test.c kernel/ar9285_cal.c -o "$tmp/ar9285-cal-test"
"$tmp/ar9285-cal-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-regulatory-test.c kernel/ar9285_regulatory.c -o "$tmp/ar9285-regulatory-test"
"$tmp/ar9285-regulatory-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-power-test.c kernel/ar9285_power.c kernel/ar9285_regulatory.c -o "$tmp/ar9285-power-test"
"$tmp/ar9285-power-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-tables-test.c kernel/ar9285_tables.c kernel/ar9285_regulatory.c -o "$tmp/ar9285-tables-test"
"$tmp/ar9285-tables-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-engine-test.c kernel/ar9285_engine.c -o "$tmp/ar9285-engine-test"
"$tmp/ar9285-engine-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-transport-test.c kernel/ar9285_transport.c kernel/ar9285_engine.c kernel/ar9285_dma.c kernel/ar9285_cal.c -o "$tmp/ar9285-transport-test"
"$tmp/ar9285-transport-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-rxcal-test.c kernel/ar9285_cal.c -o "$tmp/ar9285-rxcal-test"
"$tmp/ar9285-rxcal-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-amsdu-test.c kernel/wifi_amsdu.c -o "$tmp/wifi-amsdu-test"
"$tmp/wifi-amsdu-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-pacal-test.c kernel/ar9285_cal.c -o "$tmp/ar9285-pacal-test"
"$tmp/ar9285-pacal-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-clcal-test.c kernel/ar9285_cal.c -o "$tmp/ar9285-clcal-test"
"$tmp/ar9285-clcal-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -DDEVIL_EMBED_REGDB -Itests/fixtures -Ikernel tests/ar9285-init-test.c kernel/ar9285_init.c kernel/ar9285_eeprom.c kernel/ar9285_reset.c kernel/ar9285_cal.c kernel/ar9285_tables.c kernel/ar9285_power.c kernel/ar9285_regulatory.c kernel/ar9285_transport.c kernel/ar9285_engine.c kernel/ar9285_dma.c -o "$tmp/ar9285-init-test"
"$tmp/ar9285-init-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-frag-test.c kernel/wifi_frag.c -o "$tmp/wifi-frag-test"
"$tmp/wifi-frag-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/wifi-amsdu-crypto-test.c kernel/wifi_amsdu_crypto.c kernel/wifi_amsdu.c kernel/wifi_ccmp.c kernel/wifi_aes.c kernel/wifi_crypto.c -o "$tmp/wifi-amsdu-crypto-test"
"$tmp/wifi-amsdu-crypto-test"

clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/ar9285-profile-test.c kernel/ar9285_platform.c kernel/ar9285_regulatory.c -o "$tmp/ar9285-profile-test"
"$tmp/ar9285-profile-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/intel-mmio-test.c kernel/intel_mmio.c kernel/gpu_inventory.c -o "$tmp/intel-mmio-test"
"$tmp/intel-mmio-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/gpu-mm-test.c kernel/gpu_mm.c -o "$tmp/gpu-mm-test"
"$tmp/gpu-mm-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/gpu-native-test.c kernel/gpu_native.c kernel/gpu_mm.c -o "$tmp/gpu-native-test"
"$tmp/gpu-native-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/intel-gen6-memory-test.c kernel/intel_gen6_memory.c -o "$tmp/intel-gen6-memory-test"
"$tmp/intel-gen6-memory-test"

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/intel-gen6-device-test.c kernel/intel_gen6_device.c kernel/intel_gen6_memory.c -o "$tmp/intel-gen6-device-test"
"$tmp/intel-gen6-device-test"

# Additional graphics regression tests
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/gl-compat-test.c kernel/gl_compat.c kernel/soft3d.c -o "$tmp/gl-compat-test"
"$tmp/gl-compat-test"
echo "gl-compat GPU component test passed."
# Use distro-signed packages from the runner's configured Ubuntu repositories.
# Extract locally so this test never needs privileged installation.
if [[ ${GITHUB_ACTIONS:-} == true ]] && { ! command -v glslangValidator || ! command -v spirv-val; }; then
    (
        cd "$tmp"
        apt-get download glslang-tools spirv-tools
        for pkg in ./*.deb; do dpkg-deb -x "$pkg" shader-tools; done
    )
    export PATH="$tmp/shader-tools/usr/bin:$PATH"
    export LD_LIBRARY_PATH="$tmp/shader-tools/usr/lib/$(gcc -dumpmachine):${LD_LIBRARY_PATH:-}"
fi
tests/glsl-build-test.sh

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-test.c kernel/amd_navi10.c -o "$tmp/amd-navi10-test"
"$tmp/amd-navi10-test"
echo "amd-navi10 GPU component test passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-display-test.c kernel/amd_navi10_display.c -o "$tmp/amd-navi10-display-test"
"$tmp/amd-navi10-display-test"
echo "amd-navi10-display GPU component test passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/gpu-quiesce-test.c kernel/gpu_quiesce.c -o "$tmp/gpu-quiesce-test"
"$tmp/gpu-quiesce-test"
echo "gpu-quiesce GPU component test passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/pci-bar-size-test.c  -o "$tmp/pci-bar-size-test"
"$tmp/pci-bar-size-test"
echo "pci-bar-size GPU component test passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-bar-handoff-test.c  -o "$tmp/amd-bar-handoff-test"
"$tmp/amd-bar-handoff-test"
echo "amd-bar-handoff GPU component test passed."

# NVIDIA firmware pin authentication and Falcon boot sequencing (mock register model)
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/nvidia-falcon-test.c kernel/nvidia_falcon.c kernel/nvidia_fw_auth.c kernel/wifi_sha256.c kernel/wifi_crypto.c -o "$tmp/nvidia-falcon-test"
"$tmp/nvidia-falcon-test"
echo "nvidia-falcon firmware authentication and boot sequencing mock tests passed."

# AMD Navi10 PM4 command ring (mock consumer)
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-ring-test.c kernel/amd_navi10_ring.c -o "$tmp/amd-navi10-ring-test"
"$tmp/amd-navi10-ring-test"
echo "amd-navi10 PM4 ring mock tests passed."
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-memory-test.c kernel/amd_navi10_memory.c kernel/gpu_native.c kernel/gpu_mm.c -o "$tmp/amd-navi10-memory-test"
"$tmp/amd-navi10-memory-test"
echo "amd-navi10 native GPUVM memory adapter tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-ucode-test.c kernel/amd_navi10_ucode.c -o "$tmp/amd-navi10-ucode-test"
"$tmp/amd-navi10-ucode-test"
echo "Navi10 direct CP microcode register mock test passed."
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-engine-test.c kernel/amd_navi10_engine.c kernel/amd_navi10_ring.c kernel/amd_navi10_memory.c kernel/gpu_native.c kernel/gpu_mm.c -o "$tmp/amd-navi10-engine-test"
"$tmp/amd-navi10-engine-test"
echo "Navi10 engine startup orchestration mock tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-fw-boot-test.c kernel/amd_navi10_fw_boot.c kernel/amd_navi10_ucode.c kernel/wifi_sha256.c kernel/wifi_crypto.c -o "$tmp/amd-navi10-fw-boot-test"
"$tmp/amd-navi10-fw-boot-test"
echo "Navi10 boot firmware dispatch checks passed."
clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-provider-test.c kernel/amd_navi10_provider.c kernel/wifi_sha256.c kernel/wifi_crypto.c -o "$tmp/amd-navi10-provider-test"
"$tmp/amd-navi10-provider-test"
echo "Navi10 pinned resource provider tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-owner-test.c kernel/amd_navi10_owner.c -o "$tmp/amd-navi10-owner-test"
"$tmp/amd-navi10-owner-test"
echo "Navi10 trusted owner handoff and policy tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-dma-test.c kernel/amd_navi10_dma.c -o "$tmp/amd-navi10-dma-test"
"$tmp/amd-navi10-dma-test"
echo "Navi10 GPUVM system DMA leaf mapping tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-psp-test.c kernel/amd_navi10_psp.c -o "$tmp/amd-navi10-psp-test"
"$tmp/amd-navi10-psp-test"
echo "Navi10 PSP GPCOM firmware transport mock tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/amd-navi10-gfxhub-test.c kernel/amd_navi10_gfxhub.c -o "$tmp/amd-navi10-gfxhub-test"
"$tmp/amd-navi10-gfxhub-test"
echo "Navi10 GFXHUB VMID0 root register tests passed."

clang -O2 -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Ikernel tests/gpu-boot-test.c kernel/intel_gen6_native.c kernel/intel_gen6_memory.c kernel/vulkan_boot.c kernel/gpu_inventory.c kernel/gpu_native.c kernel/gpu_mm.c -o "$tmp/gpu-boot-test"
"$tmp/gpu-boot-test"
echo "Mock Intel boot, AMD Vulkan callback and Gen6 stage packet tests passed."
