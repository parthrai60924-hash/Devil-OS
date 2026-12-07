#include "gpu_native.h"
#include <assert.h>
int main(void){static struct gpu_native n;assert(!gpu_native_bind(&n,0x8086,1,4096,0,0));assert(!gpu_native_submit(&n,0,1,1,0,0,0));assert(gpu_native_poll(&n)==-1);return 0;}
