# CPU power management: AMD and Intel

Status: implementation added; component CI and real hardware verification are separate gates.

- AMD vendor and CPUID leaf bounds; hardware P-state, core performance boost, read-only effective frequency and direct MSR CPPC detection.
- Guarded APERF/MPERF sampling (read-only AMD aliases when advertised; standard registers as a fault-guarded fallback).
- Current AMD legacy P-state and firmware-enabled CPPC capability/request readback.
- Default boot only reads these AMD registers. The existing explicit `power-test` boot option requests autonomous CPPC on the executing CPU, only when CPPC is already enabled and firmware min/max are valid. It clears only desired performance, preserves other bits and checks readback. No enable, boost or voltage changes.
- Intel HWP and DTS paths retained. AMD thermal measurement, ACPI shared-memory CPPC, legacy P-state switching, per-core SMP policy, dynamic load governor, and resume policy restoration are not implemented.

## Verification

`bash tests/run-driver-components.sh` includes mocked CPUID/MSR tests for AMD/Intel separation, absent leaves, disabled hardware, preserved limits and write/read failures. These do not execute real privileged MSRs.

Physical validation requires a supervised lab with a backed-up test machine, stock firmware settings and a recovery path. First validate normal read-only boot; record CPU family/model, firmware version, commit SHA, serial log, feature flags, reported limits/counter availability and any fault. Compare observed counter deltas to a trusted reference OS on the same CPU. Have a qualified tester validate the optional policy separately on supported hardware while monitoring platform telemetry; record any unavailable feature as unsupported, not passed. Test multiple AMD generations and Intel regression. Do not mark physical validation complete without actual evidence. VM or hosted CI is not physical validation.

References: Linux amd-pstate documentation (https://docs.kernel.org/6.16/admin-guide/pm/amd-pstate.html), x86 CPUID feature definitions (https://codebrowser.dev/linux/linux/arch/x86/include/asm/cpufeatures.h.html), and CPPC register layout (https://codebrowser.dev/linux/linux/arch/x86/include/asm/msr-index.h.html).
