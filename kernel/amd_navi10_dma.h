#ifndef DEVIL_AMD_NAVI10_DMA_H
#define DEVIL_AMD_NAVI10_DMA_H
#include <stdint.h>
/* Owner supplies exclusive leaf entries, IOMMU-translated DMA addresses
 * and a synchronous page-table publish/TLB invalidate callback.
 * No identity-DMA assumption. 1 complete, 0 refused before modification,
 * -1 uncertain: retain mappings and allocations until engine recovery. */
typedef struct {
 volatile uint64_t *ptes;
 unsigned pages, faulted;
 void *cookie;
 int (*flush)(void *);
} amd_navi10_dma_window;
int amd_navi10_dma_map(amd_navi10_dma_window *,unsigned,const uint64_t *,unsigned,int,int);
int amd_navi10_dma_unmap(amd_navi10_dma_window *,unsigned,unsigned);
#endif
