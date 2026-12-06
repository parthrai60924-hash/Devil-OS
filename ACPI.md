# ACPI sleep, resume, and bounded AML

## Implemented

- The AML evaluator supports a bounded subset: integer and Package values, methods with arguments and locals, selected arithmetic/logical/control-flow, comparison, BCD, and bit-scan opcodes, bounded String/Buffer literals, nested Scope/Device/Processor declarations, and bounded name resolution.
- Bounded inert String and Buffer literals are retained; ToInteger supports integer, numeric-string, and buffer inputs. Logical comparison and BCD conversion operators are also supported. String conversion follows the AML decimal/0x form and bounded Buffer conversion reads at most the first eight bytes. General Buffer operators remain unsupported.
- At boot the kernel loads the DSDT followed by up to 64 checksum-validated SSDTs in root-table order. They share one bounded namespace. An unsupported definition block disables AML-based sleep types and CPPC lookup.
- SystemMemory and SystemIO OperationRegion/Field access is available only through explicit caller-supplied callbacks. A narrowly validated Generic Register resource template is supported for CPPC.
- AML _S1_ and _S3_ sleep types can be read. Optional root-level _PTS(state) and _WAK(state) methods wrap the callback-based sleep path and legacy S1 helper; a failing method stops the transition.
- The legacy fixed-I/O S1 helper validates PM1 blocks, clears wake status, requests S1, and checks for wake.
- The fixed-register S3 backend resolves the FACS from the FADT in ACPI NVS, arms a real-mode wake vector, flushes the BSP cache and can issue PM1 sleep writes for a prepared transaction. An issued request retains its wake vector until wake cleanup. Bound AP restart callbacks run before dependent devices resume.
- S3 groundwork includes a low-memory wake-trampoline builder, FACS wake-vector save/restore, dependency-ordered device suspend/resume transactions with retryable cleanup, and a CPU continuation helper.

## Still incomplete

- This is not a complete AML interpreter. Many opcodes and synchronization features are unsupported. Dynamic table loading, EC/GPE handling, general Buffer operators, String operations, and strings or buffers inside Packages are also missing. Unsupported AML fails closed.
- The normal boot path still lacks a platform S3 caller that reserves and identity-maps low memory, configures wake sources, registers real device suspend/resume handlers and restores BSP CPU/APIC/interrupt state before wake cleanup. A physical sleep/wake cycle remains unverified.
- S4, S0ix, and hardware-reduced sleep are not implemented.
- ACPI and S3 fixtures are software tests only. They do not prove real hardware sleep, wake, or full device restoration.

Host fixtures cover AML values, operation regions, CPPC descriptors, sleep callback ordering, and S3 transaction cleanup. These tests are software-only and do not verify physical sleep/resume.
