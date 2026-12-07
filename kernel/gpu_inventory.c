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

const char *gpu_nvidia_architecture(const pci_device_t *d){
    if(gpu_classify(d)!=GPU_NVIDIA)return 0;
    switch(d->device_id){
        case 0x1b80:return "Pascal GP104";
        case 0x1db4:return "Volta GV100";
        case 0x1e04:return "Turing TU102";
        case 0x2204:return "Ampere GA102";
        case 0x2684:return "Ada AD102";
        default:return 0;
    }
}
