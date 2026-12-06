# Driver upgrade status
RTL8139: polling TX/RX and DHCP integration; prior CI compiled/linked. Functional test outstanding.
VirtIO net: transitional legacy split queues, polling TX/RX and DHCP integration. Modern PCI transport not supported.
AHCI and NVMe: explicit boot-menu read-only VFS backends with capacity discovery and existing DVFS snapshot validation. No writes, no hotplug or arbitrary filesystem formats. VM testing pending.
USB HID boot: configuration endpoint parser, keyboard translation and mouse event bridge connected to existing polling desktop. Experimental xHCI direct USB2 root-port reset, slot/address, EP0 control, endpoint configuration and interrupt-IN polling implemented in USB Test boot entry. One directly attached keyboard OR mouse; no hubs, SuperSpeed, hotplug re-enumeration or arbitrary HID. Not yet hardware tested. EHCI transfer delivery remains missing.
SMBus: explicit read-byte API on Intel ICH9/10 when BIOS already enabled host access. Not automatically probed or exercised; no broad device protocol support.
Thermal: Intel DTS acquisition through exact-instruction GP fixup, capability checks and serial reporting added; no hardware verification. CPU power: read-only APERF/MPERF counters and opt-in idle helper; no governor, frequency or voltage writes. EHCI: read-only port inventory; no transfer engine.
Full EHCI transfers and broader xHCI support, HDA capture verification, ACPI native sleep, Wi-Fi, GPU acceleration, native battery and touchpad remain incomplete.
ACPI: FADT I/O reset and limited static DSDT S5 shutdown request with shell integration added. No AML interpreter, hardware-reduced ACPI, sleep/resume, _PTS execution or battery methods. Static S5 recognizer is experimental; only supported legacy layouts should be tested in a VM.
All new hardware code requires isolated VM testing. Do not use experimental storage drivers on host disks.

CI now includes a BIOS desktop boot smoke test and an explicitly experimental xHCI keyboard input test in QEMU. The USB test is non-blocking while bring-up is in progress; a successful overall workflow does not prove USB passed. No physical disk is attached to these test VMs.
