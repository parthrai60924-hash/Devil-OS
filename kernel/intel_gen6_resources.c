#include "intel_gen6_resources.h"
#include "memory.h"
static void zero(uint64_t h,uint64_t p,uint64_t size){
 volatile uint8_t *v=(volatile uint8_t *)(uintptr_t)(h+p);
 for(uint64_t i=0;i<size;i++)v[i]=0;
}
static void release_pages(uint64_t p,unsigned count){
 for(unsigned i=0;i<count;i++)pmm_free_page(p+(uint64_t)i*4096);
}
int intel_gen6_dma_pool_allocate(intel_gen6_dma_pool *p,unsigned pages,int identity_dma){
 const uint64_t limit=1ULL<<36;
 uint64_t h=memory_get_hhdm_offset();
 if(!p||p->backing||p->scratch||p->size||p->published||!identity_dma||
 !pages||pages>4096||!h||h>UINT64_MAX-(limit-1))return 0;
 uint64_t size=(uint64_t)pages*4096;
 uint64_t backing=pmm_alloc_contiguous(pages);
 if(!backing)return 0;
 if((backing&4095)||backing>=limit||size>limit-backing){
  release_pages(backing,pages);return 0;
 }
 uint64_t scratch=pmm_alloc_dma32_page();
 if(!scratch){release_pages(backing,pages);return 0;}
 zero(h,backing,size);zero(h,scratch,4096);
 *p=(intel_gen6_dma_pool){backing,scratch,size,h,0};return 1;
}
int intel_gen6_dma_pool_release(intel_gen6_dma_pool *p){
 if(!p||p->published||!p->backing||!p->scratch||!p->size||
 (p->size&4095)||p->size>4096ULL*4096)return 0;
 zero(p->hhdm,p->backing,p->size);zero(p->hhdm,p->scratch,4096);
 release_pages(p->backing,(unsigned)(p->size/4096));pmm_free_page(p->scratch);
 *p=(intel_gen6_dma_pool){0};return 1;
}
