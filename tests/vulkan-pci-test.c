#include <assert.h>
#include "vulkan_pci.h"
static const pci_device_t devs[]={
 {.vendor_id=0x8086,.device_id=0x1234,.class_code=3},
 {.vendor_id=0x1002,.device_id=0x731f,.class_code=3},
 {.vendor_id=0x10de,.device_id=0x2204,.class_code=3,.slot=2},
 {.vendor_id=0x1af4,.device_id=0x1050,.class_code=3},
 {.vendor_id=0x8086,.device_id=1,.class_code=2}
};
unsigned pci_device_count(void){return sizeof(devs)/sizeof(devs[0]);}
const pci_device_t *pci_device_get(unsigned i){return i<pci_device_count()?&devs[i]:0;}
uint32_t pci_config_read32(const pci_device_t *d,unsigned offset){
 assert(offset==0);
 return d->slot==2?UINT32_MAX:((uint32_t)d->device_id<<16)|d->vendor_id;
}
int main(void){
 devil_vk_pci_gpu out[3];
 assert(devil_vk_discover_pci(0,0)==3);
 assert(devil_vk_discover_pci(out,1)==3);
 assert(out[0].vendor==GPU_INTEL);
 assert(devil_vk_discover_pci(out,3)==3);
 assert(out[1].vendor==GPU_AMD && out[2].vendor==GPU_VIRTIO);
 return 0;
}
