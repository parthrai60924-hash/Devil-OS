#include <assert.h>
#include <stdint.h>
#include "cpu_power.h"
#include "thermal_decode.h"
static unsigned vendor=1,ready=1,msr=1,ext=8,features=(1u<<7)|(1u<<9)|(1u<<10),cppc=1,leaf6=0;
static unsigned reads,writes,fail_id,write_fail,ignore_write;
static uint64_t enabled=1,cap=0xc0804020u,request=0xa06030b0u;
static unsigned legacy_cmd=3,legacy_status=3,legacy_writes,legacy_stall,apic_id;
static uint64_t legacy_limit=0x51;
void cpu_power_test_cpuid(uint32_t leaf,uint32_t *a,uint32_t *b,uint32_t *c,uint32_t *d){
    *a=*b=*c=*d=0;
    switch(leaf){
    case 0:*a=6;if(vendor==1){*b=0x68747541;*d=0x69746e65;*c=0x444d4163;}
        if(vendor==2){*b=0x756e6547;*d=0x49656e69;*c=0x6c65746e;}break;
    case 1:*a=0x00100f00u;*b=apic_id<<24;*d=msr<<5;*c=1u<<7;break;
    case 6:*c=leaf6;*a=0x81;break;
    case 0x80000000:*a=0x80000000u+ext;break;
    case 0x80000007:assert(ext>=7);*d=features;break;
    case 0x80000008:assert(ext>=8);*b=cppc<<27;break;
    }
}
int interrupts_is_ready(void){return ready;}
int x86_read_msr_safe(uint32_t id,uint64_t *out){
    reads++;
    if(id==fail_id)return 0;
    switch(id){
    case 0xc00102b0:*out=cap;return 1;
    case 0xc00102b1:*out=enabled;return 1;
    case 0xc00102b3:*out=request;return 1;
    case 0xc0010061:*out=legacy_limit;return 1;
    case 0xc0010062:*out=legacy_cmd;return 1;
    case 0xc0010063:*out=legacy_status;return 1;
    case 0xc0010064:case 0xc0010065:case 0xc0010066:case 0xc0010067:case 0xc0010068:case 0xc0010069:case 0xc001006a:case 0xc001006b:*out=(UINT64_C(1)<<63);return 1;
    case 0xc00000e8:case 0xe8:*out=200;return 1;
    case 0xc00000e7:case 0xe7:*out=100;return 1;
    default:return 0;
    }
}
int x86_write_hwp_request_safe(uint64_t v){(void)v;assert(0);return 0;}
int x86_write_amd_cppc_request_safe(uint64_t v){
    writes++;if(write_fail)return 0;if(!ignore_write)request=v;return 1;
}
int x86_write_amd_pstate_safe(uint64_t v){
    legacy_writes++;legacy_cmd=(unsigned)v;
    if(!legacy_stall)legacy_status=legacy_cmd;
    return 1;
}
int main(void){
    cpu_power_caps c=cpu_power_capabilities();
    assert(c.amd&&c.amd_cppc&&c.amd_pstate&&c.amd_boost&&c.aperf_mperf&&!c.hwp&&!c.dts);
    uint64_t a=0,r=0;unsigned state=0;cpu_amd_cppc_info info={0};
    assert(cpu_read_perf_counters(&a,&r)&&a==200&&r==100);
    assert(cpu_amd_read_pstate(&state)&&state==3);
    assert(cpu_amd_read_cppc(&info)&&info.lowest==32&&info.highest==192&&info.min==48&&info.max==176&&info.desired==96&&info.epp==160);
    assert(!cpu_temperature_celsius(0));
    assert(cpu_enable_amd_cppc_auto()&&request==0xa00030b0u&&writes==1);
    assert(cpu_enable_amd_cppc_auto()&&writes==1);
    request=0xa06030b0u;enabled=0;
    assert(!cpu_enable_amd_cppc_auto()&&writes==1);
    enabled=1;request=0xa06010b0u;
    assert(!cpu_enable_amd_cppc_auto()&&writes==1);
    request=0xa06030b0u;fail_id=0xc00102b0u;
    assert(!cpu_enable_amd_cppc_auto()&&writes==1);
    fail_id=0;write_fail=1;
    assert(!cpu_enable_amd_cppc_auto()&&writes==2);
    write_fail=0;ignore_write=1;
    assert(!cpu_enable_amd_cppc_auto()&&writes==3);
    ignore_write=0;ready=0;unsigned before=reads;
    assert(!cpu_amd_read_cppc(&info)&&!cpu_read_perf_counters(&a,&r)&&reads==before);
    ready=1;fail_id=0xc00000e7u;
    assert(cpu_read_perf_counters(&a,&r)&&a==200&&r==100);
    fail_id=0xe7;features=0;leaf6=1;a=9;r=8;
    assert(!cpu_read_perf_counters(&a,&r)&&a==9&&r==8);
    fail_id=0;ext=6;leaf6=0;
    c=cpu_power_capabilities();assert(c.amd&&!c.amd_cppc&&!c.amd_pstate&&!c.aperf_mperf);
    ext=8;msr=0;assert(!cpu_enable_amd_cppc_auto());msr=1;
    vendor=2;leaf6=1;c=cpu_power_capabilities();
    assert(!c.amd&&c.hwp&&c.est&&c.dts&&c.aperf_mperf&&!c.amd_cppc);
    assert(!cpu_enable_amd_cppc_auto()&&writes==3);
    vendor=1;features=(1u<<7)|(1u<<9)|(1u<<10);leaf6=0;
    request=0xa06030b0u;
    assert(cpu_amd_read_cppc(&info));
    unsigned target=0;
    assert(cpu_amd_governor_target(&info,0,&target)&&target==48);
    assert(cpu_amd_governor_target(&info,1000,&target)&&target==176);
    assert(cpu_amd_governor_target(&info,500,&target)&&target==112);
    assert(!cpu_amd_governor_target(&info,1001,&target)&&target==112);
    assert(!cpu_amd_set_desired(47)&&!cpu_amd_set_desired(177));
    assert(cpu_amd_governor_update(500)&&request==0xa07030b0u);
    assert(cpu_amd_governor_update(0)&&request==0xa03030b0u);
    assert(cpu_enable_amd_cppc_auto()&&request==0xa00030b0u);
    assert(cpu_perf_ratio_percent(100,200,250,300,&target)&&target==150);
    assert(cpu_perf_ratio_percent(UINT64_MAX-9,UINT64_MAX-9,9,9,&target)&&target==100);
    assert(!cpu_perf_ratio_percent(0,10,10,10,&target)&&target==100);
    assert(!cpu_perf_ratio_percent(100,100,1,200,&target));
    int temp=123;
    assert(amd_zen_tctl_decode(400u<<21,&temp)&&temp==50000);
    assert(amd_zen_tctl_decode((400u<<21)|(1u<<19),&temp)&&temp==1000);
    assert(!amd_zen_tctl_decode(UINT32_MAX,&temp)&&temp==1000);
    assert(!amd_zen_tctl_decode(2047u<<21,&temp)&&temp==1000);
    cpu_power_saved_policy saved;
    assert(cpu_amd_set_desired(96)&&cpu_power_policy_save(&saved));
    assert(saved.kind==CPU_POLICY_AMD_CPPC&&saved.desired==96);
    assert(cpu_amd_set_desired(120));
    apic_id=1;assert(!cpu_power_policy_restore(&saved));apic_id=0;
    assert(cpu_power_policy_restore(&saved)&&((request>>16)&255)==96);
    request=0xa06070b0u;assert(!cpu_power_policy_restore(&saved));
    request=0xa06030b0u;
    cppc=0;
    unsigned hi,lo;
    assert(cpu_amd_legacy_bounds(&hi,&lo)&&hi==1&&lo==5);
    assert(!cpu_amd_legacy_switch(0,10)&&!cpu_amd_legacy_switch(6,10)&&legacy_writes==0);
    assert(cpu_amd_legacy_switch(4,10)&&legacy_status==4&&legacy_writes==1);
    assert(cpu_power_policy_save(&saved)&&saved.kind==CPU_POLICY_AMD_LEGACY&&saved.desired==4);
    assert(cpu_amd_legacy_switch(2,10)&&cpu_power_policy_restore(&saved)&&legacy_status==4);
    legacy_stall=1;assert(!cpu_amd_legacy_switch(3,3)&&legacy_status==4);
    vendor=0;assert(!cpu_power_capabilities().aperf_mperf);
    return 0;
}
