#include "intel_gen6_resources.h"
#include <assert.h>
#include <stdint.h>
static uint8_t ram[16384];
static unsigned freed,fail;
uint64_t memory_get_hhdm_offset(void){return (uintptr_t)ram;}
uint64_t pmm_alloc_contiguous(unsigned n){assert(n==2);return 4096;}
uint64_t pmm_alloc_dma32_page(void){return fail?0:12288;}
void pmm_free_page(uint64_t p){assert(p==4096||p==8192||p==12288);freed++;}
int main(void){
 intel_gen6_dma_pool p={0};
 assert(!intel_gen6_dma_pool_allocate(&p,2,0));
 fail=1;assert(!intel_gen6_dma_pool_allocate(&p,2,1)&&freed==2);
 fail=0;ram[4096]=1;ram[12288]=1;
 assert(intel_gen6_dma_pool_allocate(&p,2,1));
 assert(p.backing==4096&&p.scratch==12288&&p.size==8192);
 assert(!ram[4096]&&!ram[12288]);
 p.published=1;assert(!intel_gen6_dma_pool_release(&p));
 p.published=0;assert(intel_gen6_dma_pool_release(&p)&&freed==5);
 return 0;
}
