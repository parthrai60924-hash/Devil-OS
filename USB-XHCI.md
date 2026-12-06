# Experimental xHCI host support

Enabled only by the existing USB Test boot entry. One controller, up to 16 slots, root-port enumeration and bounded recursive hub enumeration (up to five tiers and 15 ports per hub). Supports standard xHCI speed IDs 1–4, EP0 control, bulk IN/OUT, and boot HID interrupt IN. SuperSpeed endpoints require a valid endpoint companion descriptor. Scratchpad pages, per-slot contexts, per-endpoint rings and 64 event entries are allocated independently or with non-overlapping DMA regions.

The public interfaces in kernel/xhci.h must be used serially in the main loop, not from interrupt context. Enumerate active slots with xhci_device_info; transfer length is at most 4096 bytes. A timeout prevents subsequent reuse of the affected device. Device class drivers are responsible for protocol framing and must not change the device address, interface alternate setting, configuration, or endpoint state behind the host controller's back.

## Verification
- Host fixture exercises ring wrap, event routing, stale completions, SuperSpeed context fields and synthetic bulk completion.
- Existing keyboard and mouse QEMU smoke commands remain supported.
- Additional experimental smoke commands on the USB Test ISO: `python3 tests/qemu-smoke.py build/usb-test.iso --usb-multi`, `--usb-hub`, `--usb-super`. The last tests enumeration only, not actual USB3 bulk I/O.
- Full VM and physical testing is pending. No real hardware claim.

## Remaining limitations
No USB 3.2 custom speed-ID mapping, general isochronous/interrupt endpoints, streams, hotplug re-enumeration, hub-change polling, endpoint stall recovery, multiple host controllers, generalized HID or USB mass storage class driver. DMA pages are reserved until reset; failed or disconnected slots are not reused. Desktop HID aggregation is shared, so simultaneous same-type HID devices can interfere. Hub and SuperSpeed interoperability must be verified before default enablement.
