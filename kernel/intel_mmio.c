#include "intel_mmio.h"
#include "gpu_inventory.h"
#include "mmio.h"

static unsigned generation(uint16_t id){
    /* Selected integrated Gen6-Gen9 devices with register BAR0. */
    switch(id){
    case 0x0102:case 0x0106:case 0x010a:return 60;
    case 0x0162:case 0x0166:case 0x016a:return 70;
    case 0x0412:case 0x0416:case 0x041e:return 75;
    case 0x1612:case 0x1616:case 0x161e:return 80;
    case 0x1912:case 0x1916:case 0x191b:
    case 0x5916:case 0x5921:case 0x5927:
    case 0x3e91:case 0x3e92:case 0x3e98:case 0x3e9b:case 0x3ea5:case 0x3ea8:
        return 90;
    default:return 0;
    }
}
int intel_mmio_init(const pci_device_t *d,intel_mmio_window *w){
    if(!w)return 0;
    w->physical=0;w->base=0;w->length=0;w->generation=0;
    if(!intel_gpu_profile_lookup(d)||!generation(d->device_id)||d->header_type!=0)return 0;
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
    w->physical=base;w->base=mapped;w->length=INTEL_MMIO_REG_BYTES;w->generation=generation(d->device_id);
    return 1;
}

/* Named display registers only. Render/GT registers require forcewake and
 * are deliberately excluded until the generation-specific power backend exists.
 * PIPECONF A/B/C offsets follow the legacy i915 display register layout. */
int intel_mmio_reg_offset(unsigned gen,intel_display_reg reg,unsigned *offset){
    if(!offset)return 0;
    if(gen!=60&&gen!=70&&gen!=75&&gen!=80&&gen!=90)return 0;
    switch(reg){
    case INTEL_PIPECONF_A:*offset=0x70008;return 1;
    case INTEL_PIPECONF_B:*offset=0x71008;return 1;
    case INTEL_PIPECONF_C:
        if(gen==60)return 0;
        *offset=0x72008;return 1;
    default:return 0;
    }
}
int intel_mmio_display_read(const intel_mmio_window *w,intel_display_reg reg,
                            int display_power_held,uint32_t *value){
    unsigned off;
    if(!w||!value||!w->base||!display_power_held||
       !intel_mmio_reg_offset(w->generation,reg,&off)||
       (off&3u)||w->length<4||off>w->length-4||
       ((uintptr_t)w->base&3u))return 0;
    *value=*(volatile const uint32_t *)((volatile const uint8_t *)w->base+off);
    return 1;
}
