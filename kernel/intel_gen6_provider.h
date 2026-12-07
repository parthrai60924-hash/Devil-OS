#ifndef DEVIL_INTEL_GEN6_PROVIDER_H
#define DEVIL_INTEL_GEN6_PROVIDER_H
#include "intel_gen6_native.h"
#include "intel_gen6_resources.h"
/* Single trusted engine owner. Claim must establish GT power, exclusive
 * idle engine ownership, reserved GGTT and verified identity DMA.
 * Return stable GGTT and callbacks; claim must not publish DMA mappings.
 * Owner must retain resources throughout the native backend lifetime. */
typedef struct {
 intel_gen6_device_ggtt *ggtt;
 intel_gen6_native_ops ops;
 void *cookie;
 unsigned pages;
 uint32_t context;
 int identity_dma;
} intel_gen6_engine_claim;
typedef int (*intel_gen6_engine_claim_fn)(const pci_device_t *,intel_gen6_engine_claim *);
int intel_gen6_provider_set_owner(intel_gen6_engine_claim_fn);
int intel_gen6_provider_install(void);
#endif
