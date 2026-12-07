#include "intel_gen6_memory.h"
/* Sandy Bridge GGTT: valid bit 0; physical bits 35:32 in bits 7:4.
 * Uncached GPU access (cache-control bit 1). */
int intel_gen6_pte(uint64_t physical,uint32_t *out){
 if(!out||(physical&4095u)||physical>=((uint64_t)1<<36))return 0;
 *out=(uint32_t)(physical&0xfffff000u)|(uint32_t)((physical>>28)&0xf0u)|3u;
 return 1;
}
static int range(intel_gen6_ggtt *g,unsigned first,unsigned pages){
 return g&&g->ptes&&g->invalidate&&pages&&first<g->count&&pages<=g->count-first;
}
static void sync(intel_gen6_ggtt *g,unsigned last){
 __atomic_thread_fence(__ATOMIC_SEQ_CST);
 (void)g->ptes[last];
 g->invalidate(g->cookie);
}
int intel_gen6_ggtt_map(intel_gen6_ggtt *g,unsigned first,uint64_t physical,unsigned pages){
 uint32_t pte;
 if(!range(g,first,pages)||!intel_gen6_pte(physical,&pte)||
    (uint64_t)(pages-1)*4096>=((uint64_t)1<<36)-physical)return 0;
 for(unsigned i=0;i<pages;i++){
  (void)intel_gen6_pte(physical+(uint64_t)i*4096,&pte);
  g->ptes[first+i]=pte;
 }
 sync(g,first+pages-1);return 1;
}
int intel_gen6_ggtt_replace_scratch(intel_gen6_ggtt *g,unsigned first,unsigned pages,uint64_t scratch){
 uint32_t pte;if(!range(g,first,pages)||!intel_gen6_pte(scratch,&pte))return 0;
 for(unsigned i=0;i<pages;i++)g->ptes[first+i]=pte;
 sync(g,first+pages-1);return 1;
}

/* Map noncontiguous pinned device-visible DMA pages. Validate the entire
 * list before changing hardware. Caller serializes access and keeps the
 * address array immutable until return. */
int intel_gen6_ggtt_map_pages(intel_gen6_ggtt *g,unsigned first,const uint64_t *dma,unsigned pages){
 uint32_t pte;
 if(!dma||!range(g,first,pages))return 0;
 for(unsigned i=0;i<pages;i++)if(!intel_gen6_pte(dma[i],&pte))return 0;
 for(unsigned i=0;i<pages;i++){
  (void)intel_gen6_pte(dma[i],&pte);
  g->ptes[first+i]=pte;
 }
 sync(g,first+pages-1);return 1;
}
