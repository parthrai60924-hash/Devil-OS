#include "gpu_inventory.h"
gpu_vendor gpu_classify(const pci_device_t *d){
    if(!d||d->class_code!=3)return GPU_NONE;
    switch(d->vendor_id){
        case 0x8086:return GPU_INTEL;
        case 0x1002:return GPU_AMD;
        case 0x10de:return GPU_NVIDIA;
        case 0x1af4:return GPU_VIRTIO;
        default:return GPU_OTHER;
    }
}
const char *gpu_vendor_name(gpu_vendor v){
    switch(v){
        case GPU_INTEL:return "Intel";
        case GPU_AMD:return "AMD";
        case GPU_NVIDIA:return "NVIDIA";
        case GPU_VIRTIO:return "VirtIO";
        case GPU_OTHER:return "Other";
        default:return "Not a display controller";
    }
}
