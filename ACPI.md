# ACPI experimental sleep and AML

The root-only AML evaluator accepts a bounded subset of Name, Package, Method, Store, Return, locals, arguments and integer arithmetic. Unsupported terms, nested namespace scopes, OperationRegion, Field, GPE, EC, SSDT loading and arbitrary AML are not implemented; a failed load disables this evaluator. The existing S5 parser remains unchanged.

The legacy S1 helper uses validated PM1 fixed I/O addresses and firmware sleep types, clears WAK_STS, programs sleep type/enable and checks wake status. It must only be used by a platform that has independently quiesced devices and configured wake sources. No automatic invocation is made. Hardware-reduced ACPI, S3 real-mode wake trampoline, FACS vector, CPU/interrupt/device restoration, S4 and S0ix are not implemented. The generic callback coordinator is testable but does not supply these platform operations.

Run the ACPI AML/sleep component test via tests/run-driver-components.sh. Mock tests are not hardware tests.
