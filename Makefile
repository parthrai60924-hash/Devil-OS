
CC = /opt/local/bin/clang-mp-20
LD = /opt/local/libexec/llvm-20/bin/ld.lld
READELF = /opt/local/libexec/llvm-20/bin/llvm-readelf

CFLAGS = --target=x86_64-unknown-none-elf \
         -std=gnu11 -O2 -Wall -Wextra \
         -ffreestanding -fno-stack-protector \
         -fno-pic -fno-pie -fno-builtin \
         -fno-asynchronous-unwind-tables -fno-unwind-tables \
         -m64 -mno-red-zone -mcmodel=kernel \
         -mno-sse -mno-sse2 -mno-mmx -mno-avx \
         -fno-vectorize -fno-slp-vectorize \
         -Iinclude -Ikernel

ASFLAGS = --target=x86_64-unknown-none-elf

LDFLAGS = -m elf_x86_64 -nostdlib -static \
          -z max-page-size=0x1000 -T linker.ld

OBJECTS = build/kernel/main.o \
          build/kernel/freestanding_memory.o \
          build/kernel/serial.o \
          build/kernel/cpu.o \
          build/kernel/cpu_power.o \
          build/kernel/ehci.o \
          build/kernel/memory.o \
          build/kernel/acpi_power.o \
          build/kernel/acpi_cppc.o \
          build/kernel/acpi_pcc.o \
          build/kernel/acpi_s5.o \
          build/kernel/aml.o \
          build/kernel/acpi_sleep.o \
          build/kernel/acpi_s3.o \
          build/kernel/acpi_s3_transaction.o \
          build/kernel/acpi_ap_restart.o \
          build/kernel/acpi_s3_wake.o \
          build/kernel/acpi_resume.o \
          build/kernel/acpi_cpu_context.o \
          build/kernel/acpi_x86_state.o \
          build/kernel/vga.o \
          build/kernel/virtio_gpu.o \
          build/kernel/gpu3d_protocol.o \
          build/kernel/gpu_mm.o \
          build/kernel/gpu_native.o \
          build/kernel/vulkan_boot.o \
          build/kernel/soft3d.o \
          build/kernel/gfx_api.o \
          build/kernel/gpu_inventory.o \
          build/kernel/intel_mmio.o \
          build/kernel/intel_gen6_memory.o \
          build/kernel/intel_gen6_device.o \
          build/kernel/intel_gen6_native.o \
          build/kernel/intel_gen6_resources.o \
          build/kernel/intel_gen6_provider.o \
          build/kernel/gpu_inventory_report.o \
          build/kernel/amd_navi10.o \
          build/kernel/gpu_quiesce.o \
          build/kernel/amd_navi10_display.o \
          build/kernel/nvidia_preflight.o \
          build/kernel/nvidia_fw_auth.o \
          build/kernel/nvidia_falcon.o \
          build/kernel/amd_navi10_ring.o \
          build/kernel/amd_navi10_ucode.o \
          build/kernel/amd_navi10_fw_boot.o \
          build/kernel/amd_navi10_memory.o \
          build/kernel/amd_navi10_engine.o \
          build/kernel/amd_navi10_owner.o \
          build/kernel/amd_navi10_dma.o \
          build/kernel/amd_navi10_gfxhub.o \
          build/kernel/amd_navi10_provider.o \
          build/kernel/amd_navi10_psp.o \
          build/kernel/p256.o \
          build/kernel/wifi_scan.o \
          build/kernel/ar9285.o \
          build/kernel/ar9285_reset.o \
          build/kernel/ar9285_cal.o \
          build/kernel/ar9285_regulatory.o \
          build/kernel/ar9285_power.o \
          build/kernel/ar9285_tables.o \
          build/kernel/ar9285_eeprom.o \
          build/kernel/ar9285_dma.o \
          build/kernel/ar9285_engine.o \
          build/kernel/ar9285_transport.o \
          build/kernel/ar9285_dma_memory.o \
          build/kernel/ar9285_init.o \
          build/kernel/ar9285_platform.o \
          build/kernel/wifi_autolink.o \
          build/kernel/wifi_crypto.o \
          build/kernel/wifi_sha256.o \
          build/kernel/wifi_sae_keys.o \
          build/kernel/wifi_sae_session.o \
          build/kernel/wifi_sae_native.o \
          build/kernel/wifi_sae_h2e.o \
          build/kernel/wifi_sae_auth.o \
          build/kernel/wifi_wpa3.o \
          build/kernel/wifi_wpa3_link.o \
          build/kernel/wifi_wpa3_rekey.o \
          build/kernel/wifi_wpa3_pairwise.o \
          build/kernel/wifi_wpa3_station.o \
          build/kernel/wifi_sa_query.o \
          build/kernel/wifi_mgr.o \
          build/kernel/wifi_pmf.o \
          build/kernel/wifi_p256_validate.o \
          build/kernel/wifi_p256.o \
          build/kernel/wifi_aes.o \
          build/kernel/wifi_wpa2.o \
          build/kernel/random.o \
          build/kernel/wifi_wpa2_random.o \
          build/kernel/wifi_ccmp.o \
          build/kernel/wifi_link.o \
          build/kernel/wifi_amsdu.o \
          build/kernel/wifi_amsdu_crypto.o \
          build/kernel/wifi_frag.o \
          build/kernel/wifi_station.o \
          build/kernel/framebuffer.o \
          build/kernel/gui.o \
          build/kernel/keyboard.o \
          build/kernel/mouse.o \
          build/kernel/shell.o \
          build/kernel/vfs.o \
          build/kernel/ata.o \
          build/kernel/block_device.o \
          build/kernel/interrupts.o \
          build/kernel/interrupts_asm.o \
          build/kernel/timer.o \
          build/kernel/process.o \
          build/kernel/packages.o \
          build/kernel/dv_calc.o \
          build/kernel/dv_ted.o \
          build/kernel/dv_elf.o \
          build/kernel/scheduler.o \
          build/kernel/smp_work.o \
          build/kernel/smp_preempt.o \
          build/kernel/smp_migrate.o \
          build/kernel/audio.o \
          build/kernel/mmio.o \
          build/kernel/xhci.o \
          build/kernel/pci.o \
          build/kernel/e1000.o \
          build/kernel/rtl8139.o \
          build/kernel/virtio_net.o \
          build/kernel/usb_boot_input.o \
          build/kernel/usb_hid_boot.o \
          build/kernel/usb_desktop_input.o \
          build/kernel/smbus.o \
          build/kernel/battery.o \
          build/kernel/touchpad.o \
          build/kernel/thermal_decode.o \
          build/kernel/dhcp.o \
          build/kernel/network.o \
          build/kernel/boot_screen.o

.PHONY: all clean check

all: build/DEVIL.ELF

build/DEVIL.ELF: $(OBJECTS) linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)

build/%.o: %.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/kernel/interrupts_asm.o: kernel/interrupts.S
	mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

check: build/DEVIL.ELF
	file build/DEVIL.ELF
	$(READELF) -h build/DEVIL.ELF

clean:
	rm -rf build/kernel build/DEVIL.ELF build/DEVIL-OS.iso build/DEVIL-OS.iso.tmp


build/kernel/vfs.o: kernel/vfs.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/kernel/acpi_s3_wake.o: kernel/acpi_s3_wake.S
	mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

build/kernel/acpi_cpu_context.o: kernel/acpi_cpu_context.S
	mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

# Optional authenticated database. The certificate must be independently trusted.
REGDB ?= regulatory/regulatory.db
REGDB_SIG ?= regulatory/regulatory.db.p7s
REGDB_CERT ?= regulatory/trusted-signer.pem
ifeq ($(WITH_REGDB),1)
CFLAGS += -DDEVIL_EMBED_REGDB -Ibuild/generated
build/kernel/ar9285_regulatory.o: build/generated/verified_regdb.h
.PHONY: regdb-force
build/generated/verified_regdb.h: regdb-force $(REGDB) $(REGDB_SIG) $(REGDB_CERT) scripts/import-wireless-regdb.py
	mkdir -p $(dir $@)
	python3 scripts/import-wireless-regdb.py "$(REGDB)" "$(REGDB_SIG)" "$(REGDB_CERT)" "$@"
endif
# Rebuild when switching authenticated database configuration.
.PHONY: regdb-config-force
build/kernel/ar9285_regulatory.o: regdb-config-force

.PHONY: download-regdb
download-regdb:
	python3 scripts/download-wireless-regdb.py --certificate "$(REGDB_CERT)" --output regulatory

# Optional upstream firmware embedding. Never changes PSP policy.
ifeq ($(WITH_AMD_FW),1)
build/kernel/amd_navi10_fw_boot.o: CFLAGS += -DDEVIL_EMBED_AMD_FW -Ibuild/generated
build/kernel/amd_navi10_fw_boot.o: build/generated/amd_fw_generated.h
build/generated/amd_fw_generated.h: scripts/embed-amd-navi10-firmware.py
	python3 $< $@
endif
.PHONY: amd-fw-config-force
build/kernel/amd_navi10_fw_boot.o: amd-fw-config-force
