#include "intel_gen6_device.h"
#include <assert.h>
static uint32_t regs[0x10100c/4],ptes[4];
static unsigned calls;
uint64_t pci_mmio_bar(const pci_device_t *d,unsigned i){(void)d;(void)i;return 0x400000;}
uint32_t pci_config_read32(const pci_device_t *d,unsigned i){return i==0?((uint32_t)d->device_id<<16|d->vendor_id):0x100;}
uint16_t pci_read_command(const pci_device_t *d){(void)d;return 2;}
volatile void *mmio_map_boot_window(uint64_t phys,unsigned bytes){assert(phys==0x600010&&bytes==16);calls++;return ptes;}
int main(void){
 pci_device_t d={.vendor_id=0x8086,.device_id=0x0102,.class_code=3};
 intel_mmio_window w={0x400000,regs,sizeof(regs),60};
 intel_gen6_device_ggtt g={0};
 assert(intel_gen6_ggtt_entries(0x100)==262144&&intel_gen6_ggtt_entries(0x200)==524288&&!intel_gen6_ggtt_entries(0x300));
 assert(!intel_gen6_ggtt_open(&g,&d,&w,0x200000,4,4)&&!calls);
 assert(!intel_gen6_ggtt_open(&g,&d,&w,0x400000,262143,4)&&!calls);
 assert(intel_gen6_ggtt_open(&g,&d,&w,0x400000,4,4)&&calls==1);
 assert(intel_gen6_ggtt_map(&g.ggtt,0,0x1000,2)&&ptes[0]==0x1003&&ptes[1]==0x2003&&regs[0x101008/4]==1);
 assert(!intel_gen6_ggtt_open(&g,&d,&w,0x400000,4,4));
 return 0;
}
