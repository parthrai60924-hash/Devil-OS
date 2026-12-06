#include "cpu_power.h"
#include "interrupts.h"
#include "thermal_decode.h"
extern int x86_read_msr_safe(uint32_t,uint64_t *);
extern int x86_write_amd_cppc_request_safe(uint64_t);
#ifdef CPU_POWER_TEST
extern void cpu_power_test_cpuid(uint32_t,uint32_t *,uint32_t *,uint32_t *,uint32_t *);
#define cpuid cpu_power_test_cpuid
#else
static void cpuid(uint32_t leaf,uint32_t *a,uint32_t *b,uint32_t *c,uint32_t *d){
    __asm__ volatile("cpuid":"=a"(*a),"=b"(*b),"=c"(*c),"=d"(*d):"a"(leaf),"c"(0));
}
#endif

#define AMD_CAP1 0xc00102b0u
#define AMD_ENABLE 0xc00102b1u
#define AMD_REQUEST 0xc00102b3u
#define AMD_PSTATE_STATUS 0xc0010063u
#define AMD_APERF_RO 0xc00000e8u
#define AMD_MPERF_RO 0xc00000e7u

cpu_power_caps cpu_power_capabilities(void){
    cpu_power_caps caps={0};uint32_t a,b,c,d;
    cpuid(0,&a,&b,&c,&d);
    uint32_t max_basic=a;
    int intel=b==0x756e6547u&&d==0x49656e69u&&c==0x6c65746eu;
    int amd=b==0x68747541u&&d==0x69746e65u&&c==0x444d4163u;
    if(!intel&&!amd)return caps;
    caps.amd=amd;
    if(max_basic<1)return caps;
    cpuid(1,&a,&b,&c,&d);if(!(d&(1u<<5)))return caps;
    if(intel)caps.est=(c>>7)&1;
    if(max_basic>=6){
        cpuid(6,&a,&b,&c,&d);
        if(intel){caps.dts=a&1;caps.hwp=(a>>7)&1;}
        caps.aperf_mperf=c&1;
    }
    if(amd){
        cpuid(0x80000000u,&a,&b,&c,&d);
        uint32_t max_extended=a;
        if(max_extended>=0x80000007u){
            cpuid(0x80000007u,&a,&b,&c,&d);
            caps.amd_pstate=(d>>7)&1;
            caps.amd_boost=(d>>9)&1;
            caps.amd_eff_freq_ro=(d>>10)&1;
            if(caps.amd_eff_freq_ro)caps.aperf_mperf=1;
        }
        if(max_extended>=0x80000008u){
            cpuid(0x80000008u,&a,&b,&c,&d);
            caps.amd_cppc=(b>>27)&1;
        }
    }
    return caps;
}

int cpu_temperature_celsius(int *out){
    uint64_t target,status;
    if(!out||!interrupts_is_ready()||!cpu_power_capabilities().dts)return 0;
    return x86_read_msr_safe(0x1a2,&target)&&x86_read_msr_safe(0x19c,&status)&&intel_dts_decode(target,status,out);
}
int cpu_read_perf_counters(uint64_t *actual,uint64_t *reference){
    uint64_t a,r;
    if(!actual||!reference||actual==reference||!interrupts_is_ready())return 0;
    cpu_power_caps caps=cpu_power_capabilities();
    if(!caps.aperf_mperf)return 0;
    if(caps.amd_eff_freq_ro&&x86_read_msr_safe(AMD_APERF_RO,&a)&&x86_read_msr_safe(AMD_MPERF_RO,&r)){
        *actual=a;*reference=r;return 1;
    }
    if(!x86_read_msr_safe(0xe8,&a)||!x86_read_msr_safe(0xe7,&r))return 0;
    *actual=a;*reference=r;return 1;
}
int cpu_amd_read_pstate(unsigned *state){
    uint64_t raw;
    if(!state||!interrupts_is_ready()||!cpu_power_capabilities().amd_pstate||
       !x86_read_msr_safe(AMD_PSTATE_STATUS,&raw))return 0;
    *state=(unsigned)(raw&15);return 1;
}

/* Only inspect firmware-enabled, directly accessible CPPC. No enable writes. */
static int amd_cppc_read(uint64_t *cap,uint64_t *request){
    uint64_t enabled;
    return interrupts_is_ready()&&cpu_power_capabilities().amd_cppc&&
        x86_read_msr_safe(AMD_ENABLE,&enabled)&&(enabled&1)&&
        x86_read_msr_safe(AMD_CAP1,cap)&&x86_read_msr_safe(AMD_REQUEST,request);
}
int cpu_amd_read_cppc(cpu_amd_cppc_info *out){
    uint64_t cap,req;
    if(!out||!amd_cppc_read(&cap,&req))return 0;
    cpu_amd_cppc_info info={
        .lowest=cap&255,.lowest_nonlinear=(cap>>8)&255,
        .nominal=(cap>>16)&255,.highest=(cap>>24)&255,
        .max=req&255,.min=(req>>8)&255,.desired=(req>>16)&255,.epp=(req>>24)&255
    };
    if(!info.lowest||info.lowest>info.lowest_nonlinear||
       info.lowest_nonlinear>info.nominal||info.nominal>info.highest)return 0;
    *out=info;return 1;
}

/* Opt-in autonomous mode on the current CPU only. Preserve all firmware
 * limits, EPP and extension bits. Never change boost, voltage or CPPC enable. */
int cpu_amd_set_desired(unsigned desired){
    uint64_t cap,req,readback;
    if(!amd_cppc_read(&cap,&req))return 0;
    unsigned low=cap&255,high=(cap>>24)&255,max=req&255,min=(req>>8)&255;
    unsigned nonlinear=(cap>>8)&255,nominal=(cap>>16)&255;
    if(!low||low>nonlinear||nonlinear>nominal||nominal>high||
       min<low||max>high||min>max||
       (desired&&(desired<min||desired>max)))return 0;
    uint64_t updated=(req&~(UINT64_C(255)<<16))|((uint64_t)desired<<16);
    if(updated==req)return 1;
    return x86_write_amd_cppc_request_safe(updated)&&
        x86_read_msr_safe(AMD_REQUEST,&readback)&&readback==updated;
}
int cpu_enable_amd_cppc_auto(void){return cpu_amd_set_desired(0);}

/* Same logical CPU; request only within live firmware bounds. */
int cpu_amd_governor_target(const cpu_amd_cppc_info *info,unsigned pressure,unsigned *out){
    if(!info||!out||pressure>1000||!info->min||info->min>info->max||
       info->max>255||info->min<info->lowest||info->max>info->highest)return 0;
    *out=info->min+((info->max-info->min)*pressure+500)/1000;
    return 1;
}
int cpu_amd_governor_update(unsigned pressure){
    cpu_amd_cppc_info info;unsigned target;
    return cpu_amd_read_cppc(&info)&&cpu_amd_governor_target(&info,pressure,&target)&&
        cpu_amd_set_desired(target);
}
/* Actual/reference frequency percentage; not utilization. */
int cpu_perf_ratio_percent(uint64_t a0,uint64_t r0,uint64_t a1,uint64_t r1,unsigned *out){
    uint64_t a=a1-a0,r=r1-r0;
    if(!out||!r||a>UINT64_MAX/100||r>UINT64_MAX/100)return 0;
    uint64_t ratio=a*100/r;
    if(ratio>1000)return 0;
    *out=(unsigned)ratio;return 1;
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
