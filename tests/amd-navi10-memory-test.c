#include "amd_navi10_memory.h"
#include "vulkan_boot.h"
#include <assert.h>
static uint64_t ptes[4];
static uint8_t vram[8192],shadow[16384];
static unsigned flushes,runs;
static int flush_rc=1,run_rc=1;
static int flush(void *p){(void)p;flushes++;return flush_rc;}
static int sync_mem(void *p,uint64_t o,uint64_t n,int dir){(void)p;(void)o;(void)n;(void)dir;return 1;}
static int execute(void *p,uint32_t c,const uint32_t *w,unsigned n){(void)p;assert(c==1&&n==1&&w[0]==7);runs++;return run_rc;}
/* Mock the registry boundary; real kernel links vulkan_boot.c. */
int devil_vk_amd_ready(const pci_device_t *d,struct gpu_native *n,uint64_t size,const struct gpu_mm_ops *ops,void *cookie){
 return gpu_native_bind(n,d->vendor_id,d->device_id,size,ops,cookie);
}
int main(void){
 static amd_navi10_memory a;
 static struct gpu_native n;
 pci_device_t d={.vendor_id=0x1002,.device_id=0x731f,.class_code=3};
 amd_navi10_memory_resources r={.ptes=ptes,.vram=vram,.shadow=shadow,.va_base=0x10000,
 .vram_pa=0x800000,.vram_size=sizeof vram,.shadow_size=sizeof shadow,.pages=4,.context=1,
 .invalidate=flush,.sync=sync_mem,.run=execute};
 ptes[0]=1;assert(!amd_navi10_memory_bind(&a,&n,&d,&r));ptes[0]=0;
 assert(amd_navi10_memory_bind(&a,&n,&d,&r));
 assert(!amd_navi10_memory_alloc(&a,0x9000,4096));
 assert(!amd_navi10_memory_alloc(&a,0x14000,4096));
 unsigned x=amd_navi10_memory_alloc(&a,0x10000,8192),y=amd_navi10_memory_alloc(&a,0x12000,8192);
 assert(x&&y&&gpu_mm_resident(&n.mm,x));
 assert(ptes[0]==0x800061&&ptes[1]==0x801061&&flushes==1);
 vram[0]=42;vram[8191]=99;
 assert(gpu_mm_resident(&n.mm,y)&&!ptes[0]&&!ptes[1]&&ptes[2]==0x800061);
 assert(vram[0]==0&&vram[8191]==0);
 assert(gpu_mm_resident(&n.mm,x)&&vram[0]==42&&vram[8191]==99);
 assert(gpu_mm_free(&n.mm,x));
 x=amd_navi10_memory_alloc(&a,0x10000,8192);
 assert(x&&gpu_mm_resident(&n.mm,x)&&vram[0]==0&&vram[8191]==0);
 uint32_t w=7;
 assert(gpu_native_submit(&n,0,1,x,0,&w,1)&&gpu_native_poll(&n)==1&&runs==1);
 flush_rc=0;
 assert(!gpu_mm_free(&n.mm,x)&&gpu_mm_faulted(&n.mm));
 assert(gpu_native_poll(&n)==-1&&!gpu_mm_free(&n.mm,x));
 return 0;
}
