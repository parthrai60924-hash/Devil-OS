#ifndef DEVIL_INTEL_GEN6_RESOURCES_H
#define DEVIL_INTEL_GEN6_RESOURCES_H
#include <stdint.h>
typedef struct {
 uint64_t backing,scratch,size,hhdm;
 unsigned published;
} intel_gen6_dma_pool;
/* Boot BSP only. identity_dma must be established by the platform DMA
 * owner (not inferred from physical addresses). The pool stays pinned
 * after publication; release is only for an unpublished pool. */
int intel_gen6_dma_pool_allocate(intel_gen6_dma_pool *,unsigned pages,int identity_dma);
int intel_gen6_dma_pool_release(intel_gen6_dma_pool *);
#endif
