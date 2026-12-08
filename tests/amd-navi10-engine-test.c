#include "amd_navi10_engine.h"
#include <assert.h>
static _Alignas(256) volatile uint32_t ring[64];
static volatile uint32_t fence;
static uint64_t pte[1];
static uint8_t vram[4096],shadow[4096];
static unsigned stage,timeout,registered;
static int ok(void *p){(void)p;return 1;}
static int verify(void *p,unsigned i,const uint8_t *b,size_t n){(void)p;(void)i;(void)b;(void)n;return 1;}
static int sync_uc(void *p,unsigned i,const amd_navi10_ucode_image *im){(void)p;(void)i;(void)im;return 1;}
static void delay(void *p,unsigned n){(void)p;(void)n;}
static int sync_mem(void *p,uint64_t o,uint64_t n,int dir){(void)p;(void)o;(void)n;(void)dir;return 1;}
static int run(void *p,uint32_t c,const uint32_t *w,unsigned n){(void)p;(void)c;(void)w;(void)n;return 1;}
static int prepare(void *p){(void)p;assert(stage==0);stage=1;return 1;}
int amd_navi10_load_ucode(const amd_navi10_ucode_io *io,const amd_navi10_ucode_image im[AMD_UCODE_COUNT]){
 (void)io;(void)im;assert(stage==1);stage=2;return 1;
}
static int psp(void *p){(void)p;assert(stage==1);stage=2;return 1;}
static int psp_fail(void *p){(void)p;assert(stage==1);return 0;}
static int program(void *p,uint64_t va,unsigned d){(void)p;assert(stage==2&&va==0x10000&&d==64);stage=3;return 1;}
static int start(void *p){(void)p;assert(stage==3);stage=4;return 1;}
static int rp(void *p,uint32_t *v){(void)p;*v=0;return 1;}
static int commit(void *p,uint32_t v){(void)p;assert(stage==4&&v==8);assert(ring[2]==0x20000);if(!timeout)fence=ring[4];stage=5;return 1;}
static int sync_f(void *p,int dir){(void)p;if(dir)assert(stage==5);return 1;}
int amd_navi10_memory_bind(amd_navi10_memory *a,struct gpu_native *n,const pci_device_t *d,const amd_navi10_memory_resources *r){
 (void)a;(void)n;(void)d;(void)r;assert(stage==5&&fence==0xa10f3e91u);registered++;return 1;
}
int main(void){
 static amd_navi10_engine e,bad,secure,denied;
 pci_device_t d={.vendor_id=0x1002,.device_id=0x731f,.class_code=3};
 amd_navi10_engine_resources r={.memory={.ptes=pte,.vram=vram,.shadow=shadow,.context=1,.va_base=0x30000,.shadow_size=4096,.invalidate=ok,.sync=sync_mem,.run=run},
 .ucode={.authorize=ok,.verify=verify,.sync=sync_uc,.delay_us=delay},.ring_cpu=ring,.fence_cpu=&fence,.ring_va=0x10000,.fence_va=0x20000,.ring_dwords=64,.ring_align=8,.prepare_vm=prepare,.program_ring=program,.start_cp=start,.read_rptr=rp,.commit_wptr=commit,.sync_fence=sync_f,.delay_us=delay};
 for(unsigned i=0;i<AMD_UCODE_COUNT;i++){r.images[i].gpu_va=0x40000+i*4096;r.images[i].pinned_bytes=4096;}
 r.fence_va=r.ring_va;assert(!amd_navi10_engine_start(&e,&d,&r)&&stage==0);
 r.fence_va=0x20000;assert(amd_navi10_engine_start(&e,&d,&r)==1&&e.state==AMD_ENGINE_READY&&registered==1);
 stage=0;timeout=1;assert(amd_navi10_engine_start(&bad,&d,&r)==-1&&bad.state==AMD_ENGINE_FAULT&&registered==1);
 assert(!amd_navi10_engine_start(&bad,&d,&r));
 stage=0;timeout=0;r.psp_load=psp;
 assert(amd_navi10_engine_start(&secure,&d,&r)==1&&secure.state==AMD_ENGINE_READY&&registered==2);
 stage=0;r.psp_load=psp_fail;
 assert(amd_navi10_engine_start(&denied,&d,&r)==-1&&denied.state==AMD_ENGINE_FAULT&&stage==1&&registered==2);
 return 0;
}
