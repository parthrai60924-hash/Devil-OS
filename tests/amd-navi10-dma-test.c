#include "amd_navi10_dma.h"
#include <assert.h>
static unsigned calls;
static int ok=1;
static int flush(void *p){(void)p;calls++;return ok;}
int main(void){
 uint64_t ptes[4]={0},dma[]={0x100000,0x300000};
 amd_navi10_dma_window w={.ptes=ptes,.pages=4,.flush=flush};
 assert(!amd_navi10_dma_map(&w,3,dma,2,1,0)&&!calls);
 assert(!amd_navi10_dma_map(&w,0,dma,2,1,1)&&!calls);
 dma[1]++;assert(!amd_navi10_dma_map(&w,0,dma,2,1,0)&&!ptes[0]);dma[1]--;
 assert(amd_navi10_dma_map(&w,1,dma,2,1,0)==1&&ptes[1]==0x100067&&ptes[2]==0x300067);
 assert(!amd_navi10_dma_map(&w,1,dma,1,0,1)&&calls==1);
 assert(amd_navi10_dma_unmap(&w,1,2)==1&&!ptes[1]&&!ptes[2]);
 assert(amd_navi10_dma_map(&w,0,dma,1,0,1)==1&&ptes[0]==0x100037);
 ok=0;assert(amd_navi10_dma_unmap(&w,0,1)==-1&&w.faulted);
 assert(!amd_navi10_dma_map(&w,0,dma,1,1,0)&&calls==4);
 return 0;
}
