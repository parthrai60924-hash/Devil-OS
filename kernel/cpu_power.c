#include "cpu_power.h"
#include "interrupts.h"
#include "thermal_decode.h"
extern int x86_read_msr_safe(uint32_t,uint64_t *);
static void cpuid(uint32_t leaf,uint32_t *a,uint32_t *b,uint32_t *c,uint32_t *d){
    __asm__ volatile("cpuid":"=a"(*a),"=b"(*b),"=c"(*c),"=d"(*d):"a"(leaf),"c"(0));
}
cpu_power_caps cpu_power_capabilities(void){
    cpu_power_caps caps={0};uint32_t a,b,c,d;
    cpuid(0,&a,&b,&c,&d);
    if(a<6||b!=0x756e6547u||d!=0x49656e69u||c!=0x6c65746eu)return caps;
    cpuid(1,&a,&b,&c,&d);if(!(d&(1u<<5)))return caps;
    caps.est=(c>>7)&1;
    cpuid(6,&a,&b,&c,&d);
    caps.dts=a&1;caps.hwp=(a>>7)&1;caps.aperf_mperf=c&1;
    return caps;
}
int cpu_temperature_celsius(int *out){
    uint64_t target,status;
    if(!out||!interrupts_is_ready()||!cpu_power_capabilities().dts)return 0;
    return x86_read_msr_safe(0x1a2,&target)&&x86_read_msr_safe(0x19c,&status)&&intel_dts_decode(target,status,out);
}
int cpu_read_perf_counters(uint64_t *actual,uint64_t *reference){
    uint64_t a,r;
    if(!actual||!reference||!interrupts_is_ready()||!cpu_power_capabilities().aperf_mperf)return 0;
    if(!x86_read_msr_safe(0xe8,&a)||!x86_read_msr_safe(0xe7,&r))return 0;
    *actual=a;*reference=r;return 1;
}
void cpu_idle_once(void){
    uint64_t f;__asm__ volatile("pushfq; popq %0":"=r"(f));
    if(f&(1u<<9))__asm__ volatile("hlt":::"memory");
    else __asm__ volatile("pause");
}

/* Only select autonomous performance on an already-enabled HWP system.
 * Keep firmware min/max, energy preference and all other policy bits. */
extern int x86_write_hwp_request_safe(uint64_t);
int cpu_enable_hwp_auto(void){
    uint64_t enabled,caps,request,readback;
    if(!interrupts_is_ready()||!cpu_power_capabilities().hwp)return 0;
    if(!x86_read_msr_safe(0x770,&enabled)||!(enabled&1)||
       !x86_read_msr_safe(0x771,&caps)||!x86_read_msr_safe(0x774,&request))return 0;
    unsigned low=(caps>>24)&255,high=caps&255,min=request&255,max=(request>>8)&255;
    if(!low||low>high||min<low||max>high||min>max||(request&(UINT64_C(1)<<42)))return 0;
    uint64_t updated=request&~(UINT64_C(255)<<16);
    if(updated==request)return 1;
    return x86_write_hwp_request_safe(updated)&&x86_read_msr_safe(0x774,&readback)&&readback==updated;
}
