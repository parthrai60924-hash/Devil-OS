#ifndef DEVIL_VULKAN_PCI_H
#define DEVIL_VULKAN_PCI_H
#include "gpu_inventory.h"
typedef struct {
    pci_device_t pci;
    gpu_vendor vendor;
} devil_vk_pci_gpu;
/* Run after pci_probe, with PCI inventory access serialized.
 * Returns total live candidates, writes at most capacity entries.
 * No PCI writes and no claim of Vulkan capability. */
static inline unsigned devil_vk_discover_pci(devil_vk_pci_gpu *out, unsigned capacity)
{
    unsigned found=0;
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        if(!d || d->vendor_id==0xffff || !d->vendor_id)continue;
        gpu_vendor vendor=gpu_classify(d);
        if(vendor==GPU_NONE)continue;
        uint32_t id=pci_config_read32(d,0);
        if(id!=((uint32_t)d->device_id<<16 | d->vendor_id))continue;
        if(out && found<capacity){
            out[found].pci=*d;
            out[found].vendor=vendor;
        }
        found++;
    }
    return found;
}
#endif
