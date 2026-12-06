# Driver upgrade status
RTL8139 legacy PCI: polling TX/RX and DHCP backend implemented. Previous CI kernel compiled and linked, not hardware tested.
VirtIO net transitional PCI 1af4:1000: legacy split queues, MAC, polling TX/RX, DHCP backend added. Modern-only devices, offloads, MSI-X and multiqueue not supported.
AHCI and NVMe: parameterized read-only 512-byte sector APIs based on existing diagnostics. No filesystem selection or writes; no use on physical disks. NVMe diagnostic now requires 512-byte namespace blocks.
USB boot keyboard/mouse and Intel thermal conversion linked but no controller transport or safe MSR reads.
EHCI, full HID, ACPI sleep/shutdown, HDA input verification, Wi-Fi, GPU, SMBus, CPU power management, battery, touchpad remain incomplete.
ISO packaging uses an appended GPT EFI partition; updated CI not verified.
