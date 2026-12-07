#include <assert.h>
#include "intel_mmio.h"
static uint32_t id=0x19128086,cmd=2,low=0xf0000004,high=1;
static unsigned calls;
static int fail;
uint32_t pci_config_read32(const pci_device_t *d,unsigned off){
    (void)d;switch(off){case 0:return id;case 4:return cmd;case 0x10:return low;case 0x14:return high;default:return UINT32_MAX;}
}
volatile void *mmio_map_boot_window(uint64_t p,unsigned n){
    assert(p==0x1f0000000ull&&n==INTEL_MMIO_REG_BYTES);calls++;return fail?0:(volatile void *)0x1000;
}
int main(void){
    pci_device_t d={0};d.vendor_id=0x8086;d.device_id=0x1912;d.class_code=3;
    intel_mmio_window w;
    assert(intel_mmio_init(&d,&w)&&w.physical==0x1f0000000ull&&w.base&&w.length==INTEL_MMIO_REG_BYTES);
    cmd=0;assert(!intel_mmio_init(&d,&w)&&!w.base);cmd=2;
    low=1;assert(!intel_mmio_init(&d,&w));low=0xf0000004;
    d.device_id=0x56b3;assert(!intel_mmio_init(&d,&w));d.device_id=0x1912;
    id=UINT32_MAX;assert(!intel_mmio_init(&d,&w));id=0x19128086;
    assert(!intel_mmio_init(0,&w)&&!intel_mmio_init(&d,0)&&calls==1);
    low=0xf0001004;assert(!intel_mmio_init(&d,&w)&&calls==1);low=0xf0000004;
    fail=1;assert(!intel_mmio_init(&d,&w)&&!w.base&&calls==2);
    unsigned off=0;uint32_t value=0;
    static uint32_t registers[INTEL_MMIO_REG_BYTES/4];
    assert(intel_mmio_reg_offset(60,INTEL_PIPECONF_A,&off)&&off==0x70008);
    assert(!intel_mmio_reg_offset(60,INTEL_PIPECONF_C,&off));
    assert(intel_mmio_reg_offset(70,INTEL_PIPECONF_C,&off)&&off==0x72008);
    assert(!intel_mmio_reg_offset(110,INTEL_PIPECONF_A,&off));
    assert(!intel_mmio_reg_offset(90,(intel_display_reg)99,&off));
    w.base=registers;w.length=sizeof registers;w.generation=90;
    registers[0x70008/4]=0x12345678;
    assert(!intel_mmio_display_read(&w,INTEL_PIPECONF_A,0,&value));
    assert(intel_mmio_display_read(&w,INTEL_PIPECONF_A,1,&value)&&value==0x12345678);
    w.length=4;assert(!intel_mmio_display_read(&w,INTEL_PIPECONF_A,1,&value));
    return 0;
}
