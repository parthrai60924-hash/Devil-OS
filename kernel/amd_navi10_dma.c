#include "amd_navi10_dma.h"
/* GFX10 valid/system/snooped/execute/read/write leaf bits, NC memory type.
 * Linux amdgpu_vm.h: AMDGPU_PTE_* and AMDGPU_PTE_MTYPE_NV10. */
#define DMA_LIMIT (1ULL<<48)
static int bounds(amd_navi10_dma_window *w,unsigned first,unsigned n){
 return w&&!w->faulted&&w->ptes&&w->flush&&n&&first<w->pages&&n<=w->pages-first&&
 !((uintptr_t)w->ptes&7u);
}
static int publish(amd_navi10_dma_window *w){
 __sync_synchronize();
 if(w->flush(w->cookie)==1)return 1;
 w->faulted=1;return -1;
}
int amd_navi10_dma_map(amd_navi10_dma_window *w,unsigned first,const uint64_t *dma,unsigned n,int writable,int executable){
 if(!bounds(w,first,n)||!dma||(writable!=0&&writable!=1)||(executable!=0&&executable!=1)||
 (writable&&executable))return 0;
 for(unsigned i=0;i<n;i++){
  if(w->ptes[first+i]||dma[i]>=DMA_LIMIT||(dma[i]&4095u))return 0;
 }
 uint64_t flags=0x27u|(writable?0x40u:0)|(executable?0x10u:0);
 for(unsigned i=0;i<n;i++)w->ptes[first+i]=dma[i]|flags;
 return publish(w);
}
int amd_navi10_dma_unmap(amd_navi10_dma_window *w,unsigned first,unsigned n){
 if(!bounds(w,first,n))return 0;
 for(unsigned i=0;i<n;i++)if((w->ptes[first+i]&3u)!=3u)return 0;
 for(unsigned i=0;i<n;i++)w->ptes[first+i]=0;
 return publish(w);
}
