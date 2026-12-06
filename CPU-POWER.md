# CPU power management: AMD and Intel

Status: expanded CPU power and SMP work components committed; latest integrated CI and physical verification are separate gates.

- AMD vendor and CPUID leaf bounds; hardware P-state, core performance boost, read-only effective frequency and direct MSR CPPC detection.
- Guarded APERF/MPERF sampling (read-only AMD aliases when advertised; standard registers as a fault-guarded fallback).
- Current AMD legacy P-state and firmware-enabled CPPC capability/request readback.
- Default boot only reads these AMD registers. The existing explicit `power-test` boot option requests autonomous CPPC on the executing CPU, only when CPPC is already enabled and firmware min/max are valid. It clears only desired performance, preserves other bits and checks readback. No enable, boost or voltage changes.
- Intel HWP and DTS paths retained. AMD package Tctl monitoring is restricted to recognized Zen family/PCI root combinations, not calibrated die temperature.
- Opt-in interactive governor adjusts desired CPPC performance within firmware bounds based on recent input, not scheduler utilization.
- Opt-in AP service supports xAPIC and x2APIC register/EOI/IPI paths, with up to 64 AP workers. BSP IOAPIC routing supports physical destinations below 256; interrupt remapping and broader topologies are not implemented.
- A concurrent AP-safe work scheduler supports bounded callbacks, affinity, atomic claims, cancellation and completion tickets. The original desktop/process scheduler remains BSP-only; general preemptive SMP task migration and CPU hotplug remain unfinished.
- Direct ACPI SystemMemory CPPC supports a bounded _CPC package with Generic Register ResourceTemplates, matched to a legacy AML Processor declaration and firmware-enabled ACPI NVS registers. The opt-in BSP governor can use this fallback. PCC/PCCT negotiation, broader AML/SSDT processor discovery, and full shared-memory CPPC interoperability are not implemented.
- Legacy hardware P-state requests are supported on selected pre-Zen families with firmware-defined enabled states, live limits and bounded status confirmation. CPPC-capable processors and unsupported families are rejected. No voltage, boost or P-state-definition writes.
- CPU power policy snapshots save and restore desired AMD CPPC, Intel HWP or supported legacy P-state policy on the same logical CPU. The ACPI S1 and generic sleep coordinators invoke BSP restoration, and registry-compatible hooks are available. AP resume/restart, shared-memory CPPC resume, and physical S3 validation remain unfinished.
- The AP service and work scheduler are experimental kernel subsystems; neither is a claim of universal multicore support.

The optional four-vCPU EPYC-model QEMU smoke test asserts all three APs enter the service, acknowledge sample/policy requests and acknowledge two periodic samples. The expanded smoke test also requires three affinity-bound AP work completions. It does not assert real CPPC writes, since QEMU need not expose the relevant hardware MSRs.

## Verification

`bash tests/run-driver-components.sh` includes mocked CPUID/MSR tests for AMD/Intel separation, absent leaves, disabled hardware, preserved limits and write/read failures. These do not execute real privileged MSRs. Legacy limits/timeout, CPU identity on restoration, direct-memory CPPC descriptor parsing and concurrent work ownership have dedicated fixtures. Runs 47634949803 and 47635048427 passed all configured jobs; direct-memory CPPC component tests passed in run 47635490715. Latest integrated SMP work test must be checked separately.

Physical validation requires a supervised lab with a backed-up test machine, stock firmware settings and a recovery path. First validate normal read-only boot; record CPU family/model, firmware version, commit SHA, serial log, feature flags, reported limits/counter availability and any fault. Compare observed counter deltas to a trusted reference OS on the same CPU. Have a qualified tester validate the optional policy separately on supported hardware while monitoring platform telemetry; record any unavailable feature as unsupported, not passed. Test multiple AMD generations and Intel regression. Do not mark physical validation complete without actual evidence. VM or hosted CI is not physical validation.

References: Linux amd-pstate documentation (https://docs.kernel.org/6.16/admin-guide/pm/amd-pstate.html), x86 CPUID feature definitions (https://codebrowser.dev/linux/linux/arch/x86/include/asm/cpufeatures.h.html), and CPPC register layout (https://codebrowser.dev/linux/linux/arch/x86/include/asm/msr-index.h.html).
