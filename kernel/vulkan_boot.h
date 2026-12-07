#ifndef DEVIL_VULKAN_BOOT_H
#define DEVIL_VULKAN_BOOT_H
#include "vulkan_backend.h"
/* Serialized boot owner only. Engine lifetime must extend through all uses. */
int devil_vk_register_native(const pci_device_t *,struct gpu_native *);
unsigned devil_vk_boot_scan(void);
unsigned devil_vk_boot_connected(void);
int devil_vk_driver_ready(const pci_device_t *,struct gpu_native *,uint64_t,const struct gpu_mm_ops *,void *);
int devil_vk_intel_ready(const pci_device_t *,struct gpu_native *,uint64_t,const struct gpu_mm_ops *,void *);
int devil_vk_amd_ready(const pci_device_t *,struct gpu_native *,uint64_t,const struct gpu_mm_ops *,void *);
int devil_vk_nvidia_ready(const pci_device_t *,struct gpu_native *,uint64_t,const struct gpu_mm_ops *,void *);
#endif
