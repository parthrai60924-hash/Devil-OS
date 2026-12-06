# Experimental xHCI host support

Enabled by the existing USB Test boot entry. Supports one controller, up to 16 active slots, root/hub enumeration (five tiers and 15 ports per hub), root and hub attachment/removal polling, and safe DMA cleanup after successful Disable Slot. Failed command completion retains DMA rather than recycling it. Unsupported or failed devices are retried on reconnect, not in a tight loop.

Standard xHCI speed IDs 1–4, EP0 control, bulk IN/OUT, interrupt IN/OUT, and bounded one-packet isochronous transfers are implemented. SuperSpeed companion descriptors are validated. Boot HID uses independent per-slot/endpoint input state. Non-control endpoint STALL recovery clears USB endpoint halt, resets the controller endpoint and sets its transfer dequeue pointer. The failed application transfer is never automatically replayed.

Public APIs in kernel/xhci.h must run serially in the main loop; maximum transfer length is 4096 bytes. Periodic length is additionally limited to the configured service payload. Class drivers remain responsible for protocol framing. Use `xhci_set_interface()` to change an interface alternate setting; direct standard SET_CONFIGURATION/SET_INTERFACE control requests are blocked. A timeout quarantines the device until Disable Slot is confirmed.

A SuperSpeed SCSI Bulk-Only Transport interface is probed with a read-only INQUIRY command and checked CSW during the opt-in USB Test boot. It performs no disk sector writes or reads.

Alternate-setting selection is implemented for bounded endpoint descriptors. It prepares new endpoint contexts, issues Configure Endpoint before SET_INTERFACE, retains unchanged endpoint contexts, and quarantines the device if either step fails. The host fixture exercises an alternate bulk endpoint, switching back to the zero-endpoint setting, and rejection of a missing setting. Live background endpoints are not switched. QEMU and physical alternate-setting verification remain pending.

## Verification

- Earlier GitHub Actions run 47626554413 passed ISO build, component tests, BIOS desktop boot, USB keyboard and USB mouse tests. It predates this update.
- Local host fixtures cover transfer-ring wrap, event routing, stale completions, context fields, synthetic bulk/isochronous completion, STALL recovery command sequence, safe slot cleanup and per-device desktop HID aggregation.
- CI's existing USB keyboard case now tests unplug/replug and launches independent QEMU cases for multiple devices, a hub with two devices, and SuperSpeed enumeration plus read-only bulk INQUIRY. Individual switches: `--usb-multi`, `--usb-hub`, `--usb-super`.
- New VM results and physical USB controller interoperability are pending.

## Remaining limitations

Continuous or high-bandwidth isochronous scheduling, streams, USB 3.2 custom speed-ID mapping, arbitrary HID report parsing, multiple host controllers, fully generalized hub/TT support and a complete mass-storage class driver remain unsupported. Polling may block briefly on control requests. The implementation is experimental and not certified for real hardware.

Latest run 47629583476 failed the USB unplug/replug slot-release marker while the guest PIT was stalled. xHCI polling, delays and command deadlines now use the existing HPET-backed monotonic clock instead of scheduler ticks. Host fixture supplies a stalled PIT and advancing monotonic clock. EHCI descriptor build/test is no longer skipped merely because an earlier USB test fails; the subsequent bulk case still requires its own successful boot. Retest required.

Run 47630384039 build passed and the QEMU USB keyboard step (including unplug/replug, multiple devices, hub and SuperSpeed inquiry subprocesses) passed. Added a strict read-only SuperSpeed BOT LUN0 storage path: INQUIRY, READ CAPACITY(10), 512-byte READ(10), exact length/tag/residue/CSW validation, bounds and fail-closed interface quarantine. New VM fixture verifies a known sector on an isolated disk image; no media write command exists. New verification pending. Not a full mass-storage driver: no sense recovery, UAS, other sector sizes, multiple LUNs or VFS integration.

Run 47630750630 passed all configured build, VM and VirGL jobs, including SuperSpeed fixture read. Added opt-in USB Test read-only block backend with per-enumeration generation identity to reject stale mounts after removal/replug. New QEMU marker requires successful read through block_device_read, and host fixture checks bounds, write rejection and stale handle rejection. New verification pending. No arbitrary USB disk writes, full class coverage or physical testing.

Extended the same bounded read-only BOT storage path to USB FullSpeed and HighSpeed devices, not just SuperSpeed. New strict QEMU HighSpeed case attaches storage to a USB2-only xHCI port (p2=8,p3=4,port=5) and requires HighSpeed inquiry, fixture sector and block backend markers. Reference: https://www.kraxel.org/blog/2018/08/qemu-usb-tips/. New test pending; FullSpeed remains unverified. Run 47631503823 build passed USB block backend stale mount and write rejection fixture tests. Full USB protocol coverage and physical tests remain incomplete.

Run 47631855828 USB keyboard step passed including the strict USB2 HighSpeed storage case. Extended BOT to bounded multi-sector READ(10), data-out and no-data command handling. WRITE(10)/SYNCHRONIZE CACHE(10)/readback is restricted to the last sector of an exactly marked 8 MiB disposable fixture, never exposed via general block writes. New QEMU tests require multi-sector markers and disposable write verification; new host tests check bounds, CDB layout and exact marker validation. New verification pending. BOT reference: https://www.usb.org/sites/default/files/usbmassbulk_10.pdf . Full USB classes, streams, continuous isochronous scheduling and physical hardware remain incomplete.
