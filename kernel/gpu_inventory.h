#ifndef DEVIL_GPU_INVENTORY_H
#define DEVIL_GPU_INVENTORY_H
#include "pci.h"
/* Read-only classification. No vendor-specific MMIO, firmware or DMA. */
typedef enum {GPU_NONE,GPU_INTEL,GPU_AMD,GPU_NVIDIA,GPU_VIRTIO,GPU_OTHER} gpu_vendor;
gpu_vendor gpu_classify(const pci_device_t *);
const char *gpu_vendor_name(gpu_vendor);
const char *gpu_nvidia_architecture(const pci_device_t *);
void nvidia_preflight_report(const pci_device_t *);
void gpu_inventory_report(void);
#endif
