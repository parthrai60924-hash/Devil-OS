# ACPI experimental sleep and AML

The root-only AML evaluator accepts a bounded subset of Name, Package, Method, Store, Return, locals, arguments and integer arithmetic. Unsupported terms, nested namespace scopes, OperationRegion, Field, GPE, EC, SSDT loading and arbitrary AML are not implemented; a failed load disables this evaluator. The existing S5 parser remains unchanged.

The legacy S1 helper uses validated PM1 fixed I/O addresses and firmware sleep types, clears WAK_STS, programs sleep type/enable and checks wake status. It must only be used by a platform that has independently quiesced devices and configured wake sources. No automatic invocation is made. Hardware-reduced ACPI, S3 real-mode wake trampoline, FACS vector, CPU/interrupt/device restoration, S4 and S0ix are not implemented. The generic callback coordinator is testable but does not supply these platform operations.

Run the ACPI AML/sleep component test via tests/run-driver-components.sh. Mock tests are not hardware tests.

Follow-up: bounded AML control flow and method invocation; FACS wake vector save/restore and a relocatable x86 wake trampoline builder. These are standalone foundations, not an enabled S3 path. The trampoline needs a reserved low-memory range, 4-level identity-mapped page tables below 4 GiB without NX bits unless firmware preserves NXE, a mapped kernel stack and a no-return CPU restoration entry. No actual wake execution has been verified.

Resume follow-up: register devices in provider-to-consumer dependency order using acpi_resume_add; suspend runs in reverse order, resume forward, failures preserve the outstanding bitmask for retry. CPU continuation captures ABI-preserved registers, stack and return address; it does not restore every architectural register. Privileged descriptor restoration requires interrupts disabled and identical CR0/CR3/CR4. Real device hooks, full machine state, nested AML namespaces/regions and hardware sleep/wake still require implementation or verification. Host tests do not represent actual hardware wake.

Added bounded nested Scope/Device declaration handling and absolute, parent-relative, single-segment and explicit multi-segment name resolution. This remains a limited interpreter: no OperationRegion/Field, mutable namespace stores, SSDT merging, EC or GPE handling; unknown AML still fails closed. New tests require verification. No actual S3 sleep activation or wake verification.
