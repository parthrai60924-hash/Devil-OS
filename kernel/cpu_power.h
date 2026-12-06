#ifndef DEVIL_CPU_POWER_H
#define DEVIL_CPU_POWER_H
#include <stdint.h>
typedef struct { unsigned dts,est,hwp,aperf_mperf; unsigned amd,amd_pstate,amd_boost,amd_eff_freq_ro,amd_cppc; } cpu_power_caps;
cpu_power_caps cpu_power_capabilities(void);
int cpu_temperature_celsius(int *value);
int cpu_read_perf_counters(uint64_t *actual,uint64_t *reference);
/* Only when timer IRQs are known to be running. */
void cpu_idle_once(void);
int cpu_enable_hwp_auto(void);
typedef struct {
    unsigned lowest,lowest_nonlinear,nominal,highest,min,max,desired,epp;
} cpu_amd_cppc_info;
/* Current logical CPU, guarded reads. Outputs unchanged on failure. */
int cpu_amd_read_pstate(unsigned *state);
int cpu_amd_read_cppc(cpu_amd_cppc_info *out);
/* Opt-in, only if CPPC is already enabled and limits are valid. */
int cpu_enable_amd_cppc_auto(void);
/* Desired zero selects autonomous mode; other values obey firmware bounds. */
int cpu_amd_set_desired(unsigned desired);
int cpu_amd_governor_target(const cpu_amd_cppc_info *,unsigned pressure,unsigned *);
int cpu_amd_governor_update(unsigned pressure);
int cpu_perf_ratio_percent(uint64_t,uint64_t,uint64_t,uint64_t,unsigned *);
/* Legacy AMD hardware P-states: current logical CPU, firmware-defined
 * enabled states only. No definition, voltage, boost or limit writes. */
int cpu_amd_legacy_bounds(unsigned *fastest,unsigned *slowest);
int cpu_amd_legacy_switch(unsigned state,unsigned poll_limit);
enum {CPU_POLICY_NONE=0,CPU_POLICY_AMD_CPPC=1,CPU_POLICY_INTEL_HWP=2,CPU_POLICY_AMD_LEGACY=3};
typedef struct {unsigned kind,apic_id,desired;} cpu_power_saved_policy;
/* Save and restore the requested performance on the same logical CPU.
 * Restoration revalidates live firmware limits; never restores stale limits. */
int cpu_power_policy_save(cpu_power_saved_policy *);
int cpu_power_policy_restore(const cpu_power_saved_policy *);
/* Registry-compatible hooks. Context must be a retained cpu_power_saved_policy. */
int cpu_power_policy_suspend(void *);
int cpu_power_policy_resume(void *);
#endif
