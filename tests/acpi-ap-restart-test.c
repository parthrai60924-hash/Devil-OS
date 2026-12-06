#include <assert.h>
#include "acpi_ap_restart.h"
static uint8_t p0[4096],p1[4096];
static unsigned launched,blocked,stall;
static uint64_t clock_us;
static int stopped(void *ctx,unsigned id){(void)ctx;return id!=blocked;}
static int launch(void *ctx,unsigned id,uint32_t page){(void)ctx;assert(id==2||id==3);assert(page==(id==2?0x8000:0x9000));launched|=1u<<id;return 1;}
static int online(void *ctx,unsigned id){(void)ctx;return !stall&&(launched&(1u<<id));}
static uint64_t now(void *ctx){(void)ctx;return clock_us;}
static void relax(void *ctx){(void)ctx;clock_us+=100;}
int main(void){
    acpi_ap_restart_target t[2]={{2,p0,0x8000,0x2000,0x100000,0x200000},{3,p1,0x9000,0x2000,0x110000,0x200000}};
    acpi_ap_restart_state s={0};
    const acpi_ap_restart_ops o={0,stopped,launch,online,now,relax};
    assert(!acpi_ap_restart_prepare(&s,t,2,2));
    assert(acpi_ap_restart_prepare(&s,t,2,0));
    assert(!acpi_ap_restart_prepare(&s,t,2,0));
    blocked=3;
    assert(!acpi_ap_restart_run(&s,t,&o,1000)&&s.online==1&&s.launched==1);
    blocked=0;
    assert(acpi_ap_restart_run(&s,t,&o,1000)&&s.online==3&&s.launched==3);
    s=(acpi_ap_restart_state){0};launched=0;stall=1;
    assert(acpi_ap_restart_prepare(&s,t,2,0));
    assert(!acpi_ap_restart_run(&s,t,&o,1000)&&s.uncertain&&s.launched==1);
    stall=0;
    assert(!acpi_ap_restart_run(&s,t,&o,1000)&&launched==(1u<<2));
    return 0;
}
