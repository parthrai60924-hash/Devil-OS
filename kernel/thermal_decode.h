#ifndef DEVIL_THERMAL_DECODE_H
#define DEVIL_THERMAL_DECODE_H
#include <stdint.h>
/* Caller must verify Intel DTS support and safely acquire the two MSRs. */
int intel_dts_decode(uint64_t target, uint64_t status, int *celsius);
/* AMD reported Tctl control temperature, not calibrated Tdie. A range
 * selector indicates a 49 degree offset on supported Zen registers. */
static inline int amd_zen_tctl_decode(uint32_t raw,int *millidegrees){
    if(!millidegrees||raw==UINT32_MAX||raw==0)return 0;
    int t=(int)(raw>>21)*125;
    if(raw&(1u<<19))t-=49000;
    if(t< -40000||t>150000)return 0;
    *millidegrees=t;return 1;
}
#endif
