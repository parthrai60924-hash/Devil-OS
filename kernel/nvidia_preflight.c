#include "gpu_inventory.h"
#include "serial.h"
#include "mmio.h"
#include "nvidia_firmware_profile.h"
/* TU102/GA102/AD102 SEC2 aperture: Nouveau tu102_sec2_new and
 * ga102_sec2_new (also selected by the AD102 device table).
 * Map only the first Falcon register page, never resize an active BAR.
 * Requires independently reported BAR extent; no hardware register writes. */
static volatile void *sec2_gsp_map(const pci_device_t *d){
    const uint64_t offset=0x840000u;
    const unsigned length=4096u;
    if(d->vendor_id!=0x10de || nvidia_fw_family_for(d->device_id)!=NVIDIA_FW_GSP)return 0;
    uint32_t raw=pci_config_read32(d,0x10);
    if(raw==UINT32_MAX || (raw&7u)!=0)return 0;
    uint64_t base=pci_mmio_bar(d,0);
    uint64_t size=pci_active_ea_bar32_size(d,0);
    if(!size)size=pci_active_rebar32_size(d,0);
    if(!base || size<offset+length || base>UINT64_MAX-offset-length)return 0;
    return mmio_map_boot_window(base+offset,length);
}
/* Discovery and bounded mapping only; no DMA or GPU register writes. */
void nvidia_preflight_report(const pci_device_t *d){
    const char *arch=gpu_nvidia_architecture(d);
    if(!arch){serial_print("NVIDIA: unknown architecture; unbound\r\n");return;}
    serial_print("NVIDIA architecture: ");serial_print(arch);serial_print("\r\n");
    if(d->header_type!=0 || pci_config_read32(d,0)!=((uint32_t)d->device_id<<16|d->vendor_id)){
        serial_print("NVIDIA: PCI identity/header check failed\r\n");return;
    }
    if(!(pci_read_command(d)&2u)){serial_print("NVIDIA: memory decoding disabled\r\n");return;}
    uint32_t raw=pci_config_read32(d,0x10);
    if(raw==UINT32_MAX || (raw&1u) || (((raw>>1)&3u)!=0 && ((raw>>1)&3u)!=2) || !pci_mmio_bar(d,0)){
        serial_print("NVIDIA: no valid assigned register BAR\r\n");return;
    }
    enum nvidia_fw_family fw=nvidia_fw_family_for(d->device_id);
    if(fw==NVIDIA_FW_GSP)serial_print("NVIDIA firmware: GSP backend required; not loaded\r\n");
    else if(fw==NVIDIA_FW_LEGACY)serial_print("NVIDIA firmware: legacy backend required; not loaded\r\n");
    else serial_print("NVIDIA firmware: unsupported identity\r\n");
    if(fw==NVIDIA_FW_GSP){
        if(sec2_gsp_map(d))serial_print("NVIDIA: SEC2 Falcon register page mapped; processor not started\r\n");
        else serial_print("NVIDIA: SEC2 mapping unavailable (requires verified 32-bit BAR extent)\r\n");
    }
    serial_print("NVIDIA: PCI preflight passed; native engine remains unbound\r\n");
}
