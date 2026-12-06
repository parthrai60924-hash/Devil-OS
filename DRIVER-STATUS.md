# Driver upgrade status
RTL8139: polling TX/RX and DHCP integration; prior CI compiled/linked. Functional test outstanding.
VirtIO net: transitional legacy split queues, polling TX/RX and DHCP integration. Modern PCI transport not supported.
AHCI and NVMe: parameterized read-only 512-byte sector APIs, not VFS integration; no write path.
USB HID boot: configuration endpoint parser, keyboard translation and mouse event bridge connected to existing polling desktop. xHCI/EHCI enumeration and transfer delivery remain missing. Only one boot keyboard and mouse supported; no arbitrary HID or multitouch.
SMBus: explicit read-byte API on Intel ICH9/10 when BIOS already enabled host access. Not automatically probed or exercised; no broad device protocol support.
Thermal: Intel DTS acquisition through exact-instruction GP fixup, capability checks and serial reporting added; no hardware verification. CPU power: read-only APERF/MPERF counters and opt-in idle helper; no governor, frequency or voltage writes. EHCI: read-only port inventory; no transfer engine.
Full EHCI/xHCI transfers, HDA capture verification, ACPI sleep/shutdown, Wi-Fi, GPU acceleration, native battery and touchpad remain incomplete.
All new hardware code requires isolated VM testing. Do not use experimental storage drivers on host disks.
