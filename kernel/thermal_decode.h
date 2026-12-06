#ifndef DEVIL_THERMAL_DECODE_H
#define DEVIL_THERMAL_DECODE_H
#include <stdint.h>
/* Caller must verify Intel DTS support and safely acquire the two MSRs. */
int intel_dts_decode(uint64_t target, uint64_t status, int *celsius);
#endif
