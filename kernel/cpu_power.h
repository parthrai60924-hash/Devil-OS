#ifndef DEVIL_CPU_POWER_H
#define DEVIL_CPU_POWER_H
#include <stdint.h>
typedef struct { unsigned dts,est,hwp,aperf_mperf; } cpu_power_caps;
cpu_power_caps cpu_power_capabilities(void);
int cpu_temperature_celsius(int *value);
int cpu_read_perf_counters(uint64_t *actual,uint64_t *reference);
/* Only when timer IRQs are known to be running. */
void cpu_idle_once(void);
int cpu_enable_hwp_auto(void);
#endif
