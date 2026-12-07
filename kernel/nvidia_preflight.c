#include "gpu_inventory.h"
#include "serial.h"
#include "nvidia_firmware_profile.h"
/* Discovery only. Never enables DMA, writes PCI or GPU registers, or claims a native backend. */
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
    serial_print("NVIDIA: PCI preflight passed; native engine remains unbound\r\n");
}
