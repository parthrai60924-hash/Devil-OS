#include "vulkan_boot.h"
enum { MAX_BACKENDS=16 };
static devil_vk_backend registry[MAX_BACKENDS];
static unsigned used,connected;
int devil_vk_register_native(const pci_device_t *d,struct gpu_native *n){
    if(!d||!n||!n->ready||gpu_classify(d)==GPU_NONE||
       n->vendor!=d->vendor_id||n->device!=d->device_id||
       pci_config_read32(d,0)!=((uint32_t)d->device_id<<16|d->vendor_id))return 0;
    for(unsigned i=0;i<used;i++){
        const pci_device_t *p=&registry[i].pci;
        if(registry[i].engine==n||(p->bus==d->bus&&p->slot==d->slot&&p->function==d->function))return 0;
    }
    if(used==MAX_BACKENDS)return 0;
    registry[used].pci=*d;
    registry[used++].engine=n;
    return 1;
}
unsigned devil_vk_boot_scan(void){
    connected=0;
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        gpu_vendor v=gpu_classify(d);
        if(v==GPU_NONE)continue;
        devil_vk_pci_gpu candidate={*d,v};
        if(devil_vk_match_backend(&candidate,registry,used))connected++;
    }
    return connected;
}
unsigned devil_vk_boot_connected(void){return connected;}

/* Driver completion callback: owner must have initialized the physical
 * engine and established DMA ownership before calling. A failed registry
 * insertion leaves the engine bound but not exposed to Vulkan. */
int devil_vk_driver_ready(const pci_device_t *d,struct gpu_native *n,
    uint64_t size,const struct gpu_mm_ops *ops,void *cookie){
    if(!d||!n||n->ready||gpu_classify(d)==GPU_NONE||
       pci_config_read32(d,0)!=((uint32_t)d->device_id<<16|d->vendor_id))return 0;
    if(used==MAX_BACKENDS)return 0;
    for(unsigned i=0;i<used;i++){
        const pci_device_t *p=&registry[i].pci;
        if(registry[i].engine==n||(p->bus==d->bus&&p->slot==d->slot&&p->function==d->function))return 0;
    }
    if(!gpu_native_bind(n,d->vendor_id,d->device_id,size,ops,cookie))return 0;
    if(!devil_vk_register_native(d,n))return 0;
    (void)devil_vk_boot_scan();
    return 1;
}

/* Vendor-specific completion entry points. These are called by the eventual
 * engine owners, not by read-only PCI/MMIO probes. */
#define VENDOR_READY(name,id) \
int devil_vk_##name##_ready(const pci_device_t *d,struct gpu_native *n, \
    uint64_t size,const struct gpu_mm_ops *ops,void *cookie){ \
    return d && d->vendor_id==(id) && devil_vk_driver_ready(d,n,size,ops,cookie); \
}
VENDOR_READY(intel,0x8086)
VENDOR_READY(amd,0x1002)
VENDOR_READY(nvidia,0x10de)
#undef VENDOR_READY
