#include "acpi_ap_restart.h"
int acpi_ap_restart_prepare(acpi_ap_restart_state *s,const acpi_ap_restart_target *t,unsigned count,unsigned bsp){
    if(!s||s->prepared||!t||!count||count>ACPI_AP_RESTART_MAX)return 0;
    for(unsigned i=0;i<count;i++){
        if(t[i].apic_id==bsp||!t[i].page||t[i].physical<0x1000||t[i].physical>=0x100000||
           (t[i].physical&4095)||!t[i].stack||!t[i].entry)return 0;
        for(unsigned j=0;j<i;j++)if(t[i].apic_id==t[j].apic_id||t[i].physical==t[j].physical||
            t[i].page==t[j].page||t[i].stack==t[j].stack)return 0;
    }
    for(unsigned i=0;i<count;i++)
        if(!acpi_s3_build(t[i].page,4096,t[i].physical,t[i].cr3,t[i].stack,t[i].entry))return 0;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    s->count=count;s->launched=0;s->online=0;s->uncertain=0;s->prepared=1;return 1;
}
int acpi_ap_restart_run(acpi_ap_restart_state *s,const acpi_ap_restart_target *t,const acpi_ap_restart_ops *o,uint64_t timeout){
    if(!s||!s->prepared||!s->count||s->count>ACPI_AP_RESTART_MAX||s->uncertain||
       !t||!o||!o->stopped||!o->launch||!o->online||!o->now_us||!timeout||timeout>5000000)return 0;
    for(unsigned i=0;i<s->count;i++){
        uint64_t bit=UINT64_C(1)<<i;
        if(s->online&bit)continue;
        if(!(s->launched&bit)){
            if(!o->stopped(o->ctx,t[i].apic_id))return 0;
            /* Even a failed launch can have transferred ownership. */
            s->launched|=bit;
            if(!o->launch(o->ctx,t[i].apic_id,t[i].physical)){s->uncertain=1;return 0;}
        }
        uint64_t start=o->now_us(o->ctx);
        for(unsigned k=0;k<10000000;k++){
            if(o->online(o->ctx,t[i].apic_id)){s->online|=bit;break;}
            if(o->now_us(o->ctx)-start>=timeout)break;
            if(o->relax)o->relax(o->ctx);
        }
        if(!(s->online&bit)){s->uncertain=1;return 0;}
    }
    return 1;
}
