# Experimental xHCI host support

Enabled through the USB Test boot entry.

## Implemented

- One xHCI controller, up to 16 active device slots, root-port and hub enumeration, and polled attachment/removal handling. Hub depth and port counts are bounded.
- Control transfers plus bounded bulk, interrupt, and single-packet isochronous transfers for xHCI speed IDs 1–4. Transfers are limited to 4096 bytes; periodic transfers are also limited by the endpoint service payload.
- SuperSpeed companion descriptor validation and endpoint alternate-setting changes through xhci_set_interface(). The driver prepares endpoint contexts, configures xHCI, then sends SET_INTERFACE. Live background endpoints cannot be changed.
- Raw printer interfaces (class 7, subclass 1, protocols 1 and 2) expose active bulk endpoints, IEEE 1284 identification and a port-status byte. Interface changes update the binding. The kernel provides transport for printer-language data supplied by the caller.
- Independent per-device boot HID input state, with endpoint STALL recovery that does not replay the failed application request.
- A limited SCSI Bulk-Only Transport path: one LUN, 512-byte sectors, bounded multi-sector READ(10), and read-only storage APIs. The boot self-test may perform write/flush/readback only on an exactly marked disposable 8 MiB fixture image.

Public APIs in kernel/xhci.h must be called serially from the main loop. Class drivers are responsible for protocol framing.

## Verification

At commit a4b111d98da61255fd26c492bbf2bae7afe8c1fc, GitHub Actions passed the ISO build and host component tests, including the xHCI ring/event fixture and ACPI/AML fixtures. The alternate-setting fixture covers switching to a bulk endpoint, switching back to a zero-endpoint alternate, and rejecting a missing alternate. This run did not test physical USB hardware or an xHCI controller in QEMU.

The host xHCI fixture also checks printer alternate-setting binding, identity request encoding, short responses, status and unbinding. Physical printers remain unverified.

Earlier project QEMU runs covered selected keyboard/mouse, hub/multiple-device, and storage-fixture paths. They do not establish full USB interoperability.

## Still incomplete or unverified

- This is not full USB protocol or class coverage. Continuous/high-bandwidth isochronous scheduling, streams, custom USB 3.2 speed-ID mappings, arbitrary HID report parsing, multiple xHCI controllers, fully general hub/transaction-translator support, and a complete mass-storage driver are unsupported.
- Alternate-setting changes still need QEMU and physical-device verification.
- Physical controller interoperability is unverified. The driver is experimental and not certified for real hardware.
