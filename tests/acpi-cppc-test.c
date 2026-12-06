#include <assert.h>
#include <stdint.h>
#include "acpi_cppc.h"
static aml_namespace ns;
static uint64_t raw=0x12345078u;
static unsigned writes,deny;
static int rd(void *ctx,uint64_t addr,unsigned bytes,uint64_t *out){
    (void)ctx;if(deny||addr!=0x100||bytes!=4)return 0;*out=raw;return 1;
}
static int wr(void *ctx,uint64_t addr,unsigned bytes,uint64_t val){
    (void)ctx;if(deny||addr!=0x100||bytes!=4)return 0;raw=val;writes++;return 1;
}
int main(void){
    static const uint8_t program[]={0x5b,0x83,0x3f,0x43,0x50,0x55,0x30,0x07,0x00,0x00,0x00,0x00,0x00,0x08,0x5f,0x43,0x50,0x43,0x12,0x2e,0x11,0x0a,0x11,0x01,0x0a,0xc8,0x0a,0x96,0x0a,0x32,0x0a,0x14,0x00,0x11,0x14,0x0a,0x11,0x82,0x0c,0x00,0x00,0x08,0x08,0x03,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x79,0x00,0x0a,0x1e,0x0a,0xb4,0x00,0x00,0x00,0x00,0x00,0x00,0x01};
    aml_value value;
    assert(aml_load(&ns,program,sizeof(program)));
    assert(ns.count==2&&ns.objects[0].processor&&ns.objects[0].processor_id==7);
    assert(aml_eval_path(&ns,"CPU0_CPC",2,0,0,&value)&&value.count==17&&value.reg_mask==(1u<<7));
    const acpi_cppc_io io={0,rd,wr};acpi_cppc c;acpi_cppc_info i;
    assert(acpi_cppc_open(&c,&value,&io));
    assert(acpi_cppc_read(&c,&i)&&i.desired==0x50&&i.min==30&&i.max==180);
    assert(!acpi_cppc_set_desired(&c,29)&&!acpi_cppc_set_desired(&c,181)&&!writes);
    assert(acpi_cppc_set_desired(&c,100)&&raw==0x12346478u&&writes==1);
    assert(acpi_cppc_set_desired(&c,100)&&writes==1);
    deny=1;assert(!acpi_cppc_set_desired(&c,90));deny=0;
    value.item[16]=0;assert(!acpi_cppc_open(&c,&value,&io));
    value.item[16]=1;value.reg_meta[7]|=0x0a;assert(!acpi_cppc_open(&c,&value,&io));
    return 0;
}
