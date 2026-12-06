# Driver upgrade status
RTL8139: polling TX/RX and DHCP integration; prior CI compiled/linked. Functional test outstanding.
VirtIO net: transitional legacy split queues, polling TX/RX and DHCP integration. Modern PCI transport not supported.
AHCI and NVMe: explicit boot-menu read-only VFS backends with capacity discovery and existing DVFS snapshot validation. No writes, no hotplug or arbitrary filesystem formats. VM testing pending.
USB HID boot: configuration endpoint parser, keyboard translation and mouse event bridge connected to existing polling desktop. Experimental xHCI direct USB2 root-port reset, slot/address, EP0 control, endpoint configuration and interrupt-IN polling implemented in USB Test boot entry. One directly attached keyboard OR mouse; no hubs, SuperSpeed, hotplug re-enumeration or arbitrary HID. Not yet hardware tested. EHCI transfer delivery remains missing.
SMBus: explicit read-byte and read-word APIs on Intel ICH9/10 when BIOS already enabled host access. Not automatically probed or exercised; no broad device protocol support.
Thermal: Intel DTS acquisition through exact-instruction GP fixup, capability checks and serial reporting added; no hardware verification. CPU power: read-only APERF/MPERF counters and opt-in idle helper; no governor, frequency or voltage writes. EHCI: read-only port inventory; no transfer engine.
Full EHCI transfers and broader xHCI support, HDA capture verification, ACPI native sleep, Wi-Fi and GPU acceleration remain unimplemented. Native battery: explicit read-only Smart Battery System shell command BATTERY on supported Intel SMBus; Explicit Smart Battery Test boot entry enables periodic native taskbar readings; ACPI control-method batteries remain unsupported. Normal boot retains the original VM battery display. Touchpad: opt-in Synaptics PS/2 modern absolute packet mode, single-finger pointer and buttons; no I2C-HID, multitouch, or physical hardware validation.
ACPI: FADT I/O reset and limited static DSDT S5 shutdown request with shell integration added. No AML interpreter, hardware-reduced ACPI, sleep/resume, _PTS execution or battery methods. Static S5 recognizer is experimental; only supported legacy layouts should be tested in a VM.
All new hardware code requires isolated VM testing. Do not use experimental storage drivers on host disks.

CI now includes a BIOS desktop boot smoke test and an explicitly experimental xHCI keyboard input test in QEMU. The USB test is non-blocking while bring-up is in progress; a successful overall workflow does not prove USB passed. No physical disk is attached to these test VMs.

VirtIO GPU: experimental modern PCI 2D resource/scanout/transfer/flush with opt-in GPU Test boot entry. CPU rendering, NOT 3D acceleration. Wi-Fi: bounded beacon/probe-response parser and PCI wireless candidate inventory; no chipset radio driver, association, WPA, or connectivity. Both require further work. Latest pre-GPU build passed desktop and USB keyboard QEMU smoke tests.

Additional CI smoke tests exercise VirtIO 2D scanout and isolated QEMU DHCP for RTL8139 and legacy VirtIO. These experimental steps are non-blocking; inspect their individual logs rather than relying on the workflow's overall green status.

EHCI: opt-in high-speed direct root-port EP0 descriptor transfer via asynchronous QH/qTD schedule added. No periodic, bulk, hub or companion controller support. Additional QEMU tests use synthetic disposable disk images for EHCI/AHCI/NVMe and check actual mouse movement reports. These experimental tests are non-blocking and unverified until logs confirm each marker.

AHCI/NVMe: added explicitly opted-in sector write, flush and readback on a 64 MiB disposable fixture identified by its exact first-sector signature. Normal VFS backends remain read-only; original disk image and physical disks must not be used for the write test. HDA input DMA smoke test uses a silent virtual audio backend, not a real microphone. New test results pending.
