# ACPI sleep, resume, and bounded AML

## Implemented

- A bounded AML evaluator handles integer and Package values, methods, arguments/locals, arithmetic and logical operations, conditional/loop control flow, nested Scope/Device declarations, and bounded name resolution.
- SystemMemory and SystemIO OperationRegion/Field access is available through explicit caller-supplied byte callbacks. The kernel does not automatically bind unrestricted AML hardware I/O.
- Firmware sleep types are read from AML `_S1_` and `_S3_` packages. Optional root-level `_PTS(state)` and `_WAK(state)` methods are invoked around the callback-based sleep path and the legacy S1 helper. A failing method stops the transition.
- The legacy fixed-I/O S1 helper validates PM1 blocks, clears WAK status, requests sleep, and checks for wake.
- S3 building blocks include a relocatable low-memory wake trampoline, FACS wake-vector save/restore, dependency-ordered device suspend/resume with retryable cleanup, and an ABI-preserved CPU continuation helper.

## Not complete or hardware-verified

This is not a complete AML implementation. General Buffer/String objects, SSDT merging, EC/GPE handling, many AML opcodes and synchronization features remain unsupported; unsupported AML fails closed. Region callbacks must be explicitly authorized, and callback writes can have partial side effects if a later byte access fails.

There is no integrated S3 hardware entry and wake path. A platform still has to reserve and map low memory, configure wake sources, quiesce and restore real devices, restore full CPU/APIC/interrupt state, execute the trampoline, and validate the result on hardware. S4, S0ix, and hardware-reduced sleep are not implemented. The generic callback and transaction tests do not prove real sleep or resume.

The host fixtures cover AML evaluation and region callbacks, `_PTS`/`_WAK` callback ordering, S1 mock wake, FACS/trampoline bounds, and S3 cleanup/retry behavior. These are software tests, not hardware verification.
