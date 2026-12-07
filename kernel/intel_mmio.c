#include "intel_mmio.h"
#include "gpu_inventory.h"
#include "mmio.h"

static int allowed(uint16_t id){
    /* Selected integrated Gen6-Gen9 devices with register BAR0. */
    switch(id){
    case 0x0102:case 0x0106:case 0x010a:
    case 0x0162:case 0x0166:case 0x016a:
    case 0x0412:case 0x0416:case 0x041e:
    case 0x1612:case 0x1616:case 0x161e:
    case 0x1912:case 0x1916:case 0x191b:
    case 0x5916:case 0x5921:case 0x5927:
    case 0x3e91:case 0x3e92:case 0x3e98:case 0x3e9b:case 0x3ea5:case 0x3ea8:
        return 1;
    default:return 0;
    }
}
int intel_mmio_init(const pci_device_t *d,intel_mmio_window *w){
    if(!w)return 0;
    w->physical=0;w->base=0;w->length=0;
    if(!intel_gpu_profile_lookup(d)||!allowed(d->device_id)||d->header_type!=0)return 0;
    if(pci_config_read32(d,0)!=((uint32_t)d->device_id<<16|d->vendor_id))return 0;
    uint32_t command=pci_config_read32(d,4);
    if(command==UINT32_MAX||!(command&2u))return 0;
    uint32_t low=pci_config_read32(d,0x10);
    if(low==UINT32_MAX||(low&1u)||(low&8u))return 0;
    unsigned type=(low>>1)&3u;
    if(type!=0&&type!=2)return 0;
    uint64_t base=low&~15u;
    if(type==2){
        uint32_t high=pci_config_read32(d,0x14);
        if(high==UINT32_MAX)return 0;
        base|=(uint64_t)high<<32;
    }
    /* Gen6-Gen9 register aperture is 2 MiB, distinct from the GTT.
     * See Linux i915 intel_uncore_setup_mmio for the register extent.
     * Require natural alignment; do not probe or reprogram live BARs. */
    if(!base||(base&(INTEL_MMIO_REG_BYTES-1u)))return 0;
    volatile void *mapped=mmio_map_boot_window(base,INTEL_MMIO_REG_BYTES);
    if(!mapped)return 0;
    w->physical=base;w->base=mapped;w->length=INTEL_MMIO_REG_BYTES;
    return 1;
}
