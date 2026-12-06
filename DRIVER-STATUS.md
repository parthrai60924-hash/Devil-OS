# Driver upgrade status
RTL8139 legacy PCI 10ec:8139: polling packet TX/RX and DHCP integration implemented; not hardware tested. No C+ mode, interrupt-driven I/O, or automatic recovery after overflow. E1000 remains preferred when both are present.
USB boot keyboard/mouse and Intel thermal conversion: helpers linked; controller transfers and safe sensor reads not integrated.
Existing xHCI, ACPI and HDA code preserved. EHCI, full HID, AHCI, NVMe, VirtIO net, Wi-Fi, GPU acceleration, SMBus, CPU power management, native battery and touchpad upgrades remain incomplete.
Build ISO uses BIOS and UEFI El Torito entries for virtual optical boot; physical USB boot not verified. Do not use experimental storage code on a host disk.
