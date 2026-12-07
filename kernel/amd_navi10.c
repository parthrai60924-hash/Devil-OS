#include "amd_navi10.h"
#include "mmio.h"
/* Navi10 NBIO 2.3 instance 0 segment 2, RCC_CONFIG_MEMSIZE.
 * Linux references: navi10_ip_offset.h, nbio_2_3_offset.h,
 * nbio_v2_3.c, amdgpu_device.c (register BAR5).
 * This is read-only ASIC bring-up, not graphics-engine initialization. */
#define MEMSIZE_OFFSET ((0x0d20u + 0x00c3u) * 4u)
int amd_navi10_probe(const pci_device_t *d, uint64_t length, amd_navi10_info *out){
    if(!out)return 0;
    out->register_base=0;out->vram_mib=0;
    if(!d||d->vendor_id!=0x1002||d->device_id!=0x731f||
       d->class_code!=3||d->header_type!=0||length<MEMSIZE_OFFSET+4u)return 0;
    if(pci_config_read32(d,0)!=0x731f1002u||!(pci_read_command(d)&2u))return 0;
    /* BAR4 must not consume BAR5 as the high half of a 64-bit BAR. */
    uint32_t b4=pci_config_read32(d,0x20);
    uint32_t b5=pci_config_read32(d,0x24);
    if(b4==UINT32_MAX||b5==UINT32_MAX||((b4&7u)==4u)||
       (b5&15u)!=0)return 0;
    uint64_t base=b5&~15u;
    if(!base||(base&4095u))return 0;
    volatile uint32_t *reg=mmio_map_boot_window(base+MEMSIZE_OFFSET,4);
    if(!reg)return 0;
    uint32_t mib=*reg;
    if(!mib||mib==UINT32_MAX)return 0;
    out->register_base=base;out->vram_mib=mib;return 1;
}
