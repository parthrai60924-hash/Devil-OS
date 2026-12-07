#ifndef DEVIL_VULKAN_BACKEND_H
#define DEVIL_VULKAN_BACKEND_H
#include "vulkan_pci.h"
#include "gpu_native.h"

/* Privileged, serialized owner supplies a registry of initialized engines.
 * Registry entries and engines must remain alive during use.
 * Native engine readiness is NOT Vulkan conformance or API availability. */
typedef struct {
    pci_device_t pci;
    struct gpu_native *engine;
} devil_vk_backend;

static inline struct gpu_native *devil_vk_match_backend(
    const devil_vk_pci_gpu *gpu, const devil_vk_backend *registry, unsigned count)
{
    if (!gpu || !registry || gpu_classify(&gpu->pci)==GPU_NONE) return 0;
    const pci_device_t *d=&gpu->pci;
    if (pci_config_read32(d,0)!=((uint32_t)d->device_id<<16 | d->vendor_id)) return 0;
    struct gpu_native *match=0;
    for(unsigned i=0;i<count;i++){
        const pci_device_t *p=&registry[i].pci;
        struct gpu_native *n=registry[i].engine;
        if(!n || !n->ready || n->vendor!=d->vendor_id || n->device!=d->device_id)continue;
        if(p->bus!=d->bus || p->slot!=d->slot || p->function!=d->function ||
           p->vendor_id!=d->vendor_id || p->device_id!=d->device_id ||
           p->revision!=d->revision)continue;
        if(match)return 0; /* ambiguous ownership */
        match=n;
    }
    return match;
}
#endif
