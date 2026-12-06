#include "thermal_decode.h"
int intel_dts_decode(uint64_t target, uint64_t status, int *celsius) {
    if (!celsius || !(status & (UINT64_C(1)<<31))) return 0;
    unsigned tj=(unsigned)((target>>16)&255u);
    unsigned delta=(unsigned)((status>>16)&127u);
    if (!tj) return 0;
    *celsius=(int)tj-(int)delta;
    return 1;
}
