#ifndef DEVIL_INTEL_GEN6_MEMORY_H
#define DEVIL_INTEL_GEN6_MEMORY_H
#include <stdint.h>
/* Caller owns an inactive, reserved GGTT range, holds GT power and
 * forcewake, and supplies a verified uncached mapping of its PTEs.
 * DMA pages must remain pinned until unmapping and invalidation succeed.
 * No automatic probing, engine activation, or active-display writes. */
typedef struct {
 volatile uint32_t *ptes;
 unsigned count;
 void (*invalidate)(void *);
 void *cookie;
} intel_gen6_ggtt;
int intel_gen6_pte(uint64_t physical,uint32_t *out);
int intel_gen6_ggtt_map(intel_gen6_ggtt *,unsigned first,uint64_t physical,unsigned pages);
int intel_gen6_ggtt_replace_scratch(intel_gen6_ggtt *,unsigned first,unsigned pages,uint64_t scratch);
/* Immutable array of pinned DMA addresses, one per page. */
int intel_gen6_ggtt_map_pages(intel_gen6_ggtt *,unsigned first,const uint64_t *dma,unsigned pages);
#endif
