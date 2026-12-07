#include <assert.h>
#include "vulkan_spirv.h"
int main(void)
{
    uint32_t w[] = {0x07230203,0x00010000,0,1,0,0x00010000};
    assert(devil_spirv_preflight(w,6));
    assert(!devil_spirv_preflight(0,6));
    assert(!devil_spirv_preflight(w,5));
    w[5]=0; assert(!devil_spirv_preflight(w,6));
    w[5]=0x00020000; assert(!devil_spirv_preflight(w,6));
    w[5]=0x00010000;
    w[1]=0x00010700; assert(!devil_spirv_preflight(w,6));
    w[1]=0x00010600; assert(devil_spirv_preflight(w,6));
    w[3]=0; assert(!devil_spirv_preflight(w,6));
    w[3]=1; w[4]=1; assert(!devil_spirv_preflight(w,6));
    w[4]=0; w[0]=0; assert(!devil_spirv_preflight(w,6));
    return 0;
}
