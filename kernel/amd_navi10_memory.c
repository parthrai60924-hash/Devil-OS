#include "amd_navi10_memory.h"
#include "vulkan_boot.h"
#define PAGE 4096ULL
#define PA_LIMIT (1ULL<<48)
#define PTE_DATA 0x61ULL
static int bounds(amd_navi10_memory *a,uint32_t ctx,uint64_t va,uint64_t size,uint64_t *index){
 const amd_navi10_memory_resources *r=&a->r;
 if(ctx!=r->context||!size||(va&(PAGE-1))||(size&(PAGE-1))||va<r->va_base||
 size>r->shadow_size||va-r->va_base>r->shadow_size-size)return 0;
 *index=(va-r->va_base)/PAGE;return 1;
}
static int offset(amd_navi10_memory *a,uint64_t off,uint64_t size){
 return !(off&(PAGE-1))&&size<=a->r.vram_size&&off<=a->r.vram_size-size;
}
static int map(void *p,uint32_t ctx,uint64_t va,uint64_t off,uint64_t size){
 amd_navi10_memory *a=p;uint64_t i;
 if(!bounds(a,ctx,va,size,&i)||!offset(a,off,size))return 0;
 for(uint64_t j=0;j<size/PAGE;j++)if(a->r.ptes[i+j])return -1;
 for(uint64_t j=0;j<size/PAGE;j++)a->r.ptes[i+j]=(a->r.vram_pa+off+j*PAGE)|PTE_DATA;
 __sync_synchronize();
 return a->r.invalidate(a->r.cookie)==1?1:-1;
}
static int unmap(void *p,uint32_t ctx,uint64_t va,uint64_t size){
 amd_navi10_memory *a=p;uint64_t i;
 if(!bounds(a,ctx,va,size,&i))return 0;
 for(uint64_t j=0;j<size/PAGE;j++)if(!(a->r.ptes[i+j]&1u))return -1;
 for(uint64_t j=0;j<size/PAGE;j++)a->r.ptes[i+j]=0;
 __sync_synchronize();
 return a->r.invalidate(a->r.cookie)==1?1:-1;
}
static struct gpu_mm_object *find(amd_navi10_memory *a,uint32_t ctx,uint64_t va,uint64_t size){
 for(unsigned i=0;i<GPU_MM_SLOTS;i++){
  struct gpu_mm_object *o=&a->native->mm.objects[i];
  if(o->live&&o->ctx==ctx&&o->va==va&&o->size==size)return o;
 }
 return 0;
}
static int save(void *p,uint32_t ctx,uint64_t va,uint64_t off,uint64_t size){
 amd_navi10_memory *a=p;uint64_t i;
 if(!bounds(a,ctx,va,size,&i)||!offset(a,off,size)||!find(a,ctx,va,size))return 0;
 int rc=a->r.sync(a->r.cookie,off,size,1);if(rc!=1)return rc;
 for(uint64_t j=0;j<size;j++)a->r.shadow[i*PAGE+j]=a->r.vram[off+j];
 return 1;
}
static int load(void *p,uint32_t ctx,uint64_t va,uint64_t off,uint64_t size){
 amd_navi10_memory *a=p;uint64_t i;
 if(!bounds(a,ctx,va,size,&i)||!offset(a,off,size))return 0;
 struct gpu_mm_object *o=find(a,ctx,va,size);if(!o)return 0;
 for(uint64_t j=0;j<size;j++)a->r.vram[off+j]=o->saved?a->r.shadow[i*PAGE+j]:0;
 __sync_synchronize();
 return a->r.sync(a->r.cookie,off,size,0);
}
static int run(void *p,uint32_t ctx,const uint32_t *w,unsigned n){
 amd_navi10_memory *a=p;
 if(ctx!=a->r.context)return 0;
 if(a->draw_job)return a->draw_job(a->engine,ctx,w,n);
 return a->r.run(a->r.cookie,ctx,w,n);
}
static int disjoint(const volatile void *a,uint64_t na,const volatile void *b,uint64_t nb){
 uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
 if(na>UINTPTR_MAX-x||nb>UINTPTR_MAX-y)return 0;
 return x+na<=y||y+nb<=x;
}
int amd_navi10_memory_bind(amd_navi10_memory *a,struct gpu_native *n,const pci_device_t *d,const amd_navi10_memory_resources *r){
 static const struct gpu_mm_ops ops={map,unmap,save,load,run};
 if(!a||a->native||!n||n->ready||!d||d->vendor_id!=0x1002||d->device_id!=0x731f||
 d->class_code!=3||!r||!r->ptes||!r->vram||!r->shadow||!r->context||
 !r->invalidate||!r->sync||!r->run||!r->pages||r->pages>262144||
 ((uintptr_t)r->ptes&7u)||(r->va_base&(PAGE-1))||(r->vram_pa&(PAGE-1))||
 !r->vram_size||(r->vram_size&(PAGE-1))||r->vram_pa>=PA_LIMIT||
 r->vram_size>PA_LIMIT-r->vram_pa||r->shadow_size!=(uint64_t)r->pages*PAGE||
 r->vram_size>r->shadow_size||r->va_base>PA_LIMIT-r->shadow_size||
 !disjoint(r->ptes,(uint64_t)r->pages*8,r->vram,r->vram_size)||
 !disjoint(r->ptes,(uint64_t)r->pages*8,r->shadow,r->shadow_size)||
 !disjoint(r->vram,r->vram_size,r->shadow,r->shadow_size))return 0;
 for(unsigned j=0;j<r->pages;j++)if(r->ptes[j])return 0;
 a->native=n;a->r=*r;a->engine=0;a->draw_job=0;
 if(!devil_vk_amd_ready(d,n,r->vram_size,&ops,a)){
  /* Never forget a bound engine, even if registry insertion failed. */
  if(!n->ready)*a=(amd_navi10_memory){0};
  return 0;
 }
 return 1;
}
unsigned amd_navi10_memory_alloc(amd_navi10_memory *a,uint64_t va,uint64_t size){
 uint64_t i;
 if(!a||!a->native||!a->native->ready||!bounds(a,a->r.context,va,size,&i))return 0;
 return gpu_mm_alloc(&a->native->mm,a->r.context,va,size);
}
