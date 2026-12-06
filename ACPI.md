# ACPI sleep, resume, and bounded AML

## Implemented

- The AML evaluator supports a bounded subset: integer and Package values, methods with arguments and locals, selected arithmetic/logical/control-flow, comparison, BCD, and bit-scan opcodes, bounded String/Buffer literals, nested Scope/Device/Processor declarations, and bounded name resolution.
- Bounded inert String and Buffer literals are retained; ToInteger supports integer, numeric-string, and buffer inputs. Logical comparison and BCD conversion operators are also supported. String conversion follows the AML decimal/0x form and bounded Buffer conversion reads at most the first eight bytes. General Buffer operators remain unsupported.
- SystemMemory and SystemIO OperationRegion/Field access is available only through explicit caller-supplied callbacks. A narrowly validated Generic Register resource template is supported for CPPC.
- AML _S1_ and _S3_ sleep types can be read. Optional root-level _PTS(state) and _WAK(state) methods wrap the callback-based sleep path and legacy S1 helper; a failing method stops the transition.
- The legacy fixed-I/O S1 helper validates PM1 blocks, clears wake status, requests S1, and checks for wake.
- S3 groundwork includes a low-memory wake-trampoline builder, FACS wake-vector save/restore, dependency-ordered device suspend/resume transactions with retryable cleanup, and a CPU continuation helper.

## Still incomplete

- This is not a complete AML interpreter. Many opcodes and synchronization features are unsupported. SSDT merging, EC/GPE handling, general Buffer operators, String operations, and strings or buffers inside Packages are also missing. Unsupported AML fails closed.
- There is no integrated S3 hardware entry-and-wake path. Platform code still needs to reserve and map low memory, configure wake sources, quiesce and restore real devices, restore CPU/APIC/interrupt state, execute the trampoline, and validate resume on hardware.
- S4, S0ix, and hardware-reduced sleep are not implemented.
- ACPI and S3 fixtures are software tests only. They do not prove real hardware sleep, wake, or full device restoration.

Host fixtures cover AML values, operation regions, CPPC descriptors, sleep callback ordering, and S3 transaction cleanup. These tests are software-only and do not verify physical sleep/resume.
