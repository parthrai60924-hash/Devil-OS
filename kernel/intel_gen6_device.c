#include "intel_gen6_device.h"
#include "mmio.h"
unsigned intel_gen6_ggtt_entries(uint32_t config){
 /* GGC word at PCI offset 0x50; GGMS in bits 9:8. Only 1/2 MiB fit SNB BAR0. */
 unsigned mb=(config>>8)&3u;
 return (mb==1||mb==2)?mb*262144u:0;
}
static void invalidate(void *cookie){
 intel_gen6_device_ggtt *g=cookie;
 *g->flush=1u;
 (void)*g->flush;
}
int intel_gen6_ggtt_open(intel_gen6_device_ggtt *g,const pci_device_t *d,const intel_mmio_window *w,uint64_t bar_bytes,unsigned first,unsigned count){
 if(!g||g->ggtt.ptes||!d||!w||!w->base||w->generation!=60||
    d->vendor_id!=0x8086||(d->device_id!=0x0102&&d->device_id!=0x0106&&d->device_id!=0x010a)||
    d->header_type||d->class_code!=3||bar_bytes!=0x400000u||
    w->length<0x10100cu||!w->physical||(w->physical&0x3fffffu)||
    w->physical>UINT64_MAX-bar_bytes||pci_mmio_bar(d,0)!=w->physical||
    pci_config_read32(d,0)!=((uint32_t)d->device_id<<16|d->vendor_id)||
    !(pci_read_command(d)&2u))return 0;
 unsigned total=intel_gen6_ggtt_entries(pci_config_read32(d,0x50));
 if(!count||first>=total||count>total-first)return 0;
 volatile uint32_t *p=mmio_map_boot_window(w->physical+0x200000u+(uint64_t)first*4u,count*4u);
 if(!p)return 0;
 g->flush=(volatile uint32_t *)((volatile uint8_t *)w->base+0x101008u);
 g->first=first;
 g->ggtt=(intel_gen6_ggtt){p,count,invalidate,g};
 return 1;
}
