#ifndef DEVIL_INTEL_GEN6_DEVICE_H
#define DEVIL_INTEL_GEN6_DEVICE_H
#include "intel_gen6_memory.h"
#include "intel_mmio.h"
/* Only call with exclusive idle engine ownership, GT power/forcewake held,
 * verified 4 MiB BAR0 and an independently reserved GGTT interval.
 * DMA addresses must be pinned and device-visible (not arbitrary CPU RAM).
 * Keep the struct and MMIO mappings live until all mappings are removed.
 * No automatic activation or IOMMU bypass. */
typedef struct {
 intel_gen6_ggtt ggtt;
 volatile uint32_t *flush;
 unsigned first;
} intel_gen6_device_ggtt;
unsigned intel_gen6_ggtt_entries(uint32_t config);
int intel_gen6_ggtt_open(intel_gen6_device_ggtt *,const pci_device_t *,const intel_mmio_window *,uint64_t bar_bytes,unsigned first,unsigned count);
#endif
