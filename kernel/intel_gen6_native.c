#include "intel_gen6_native.h"
static int interval(intel_gen6_native *a,uint32_t ctx,uint64_t va,uint64_t size,unsigned *first,unsigned *pages){
 uint64_t base=(uint64_t)a->device->first*4096, span=(uint64_t)a->device->ggtt.count*4096;
 if(ctx!=a->context||!size||(va&4095)||(size&4095)||va<base||size>span||va-base>span-size)return 0;
 *first=(unsigned)((va-base)/4096);*pages=(unsigned)(size/4096);return 1;
}
static int backing(intel_gen6_native *a,uint64_t off,uint64_t size){
 return !(off&4095)&&size<=a->size&&off<=a->size-size;
}
static int map(void *p,uint32_t ctx,uint64_t va,uint64_t off,uint64_t size){
 intel_gen6_native *a=p;unsigned first,pages;
 return interval(a,ctx,va,size,&first,&pages)&&backing(a,off,size)&&intel_gen6_ggtt_map(&a->device->ggtt,first,a->dma+off,pages);
}
static int unmap(void *p,uint32_t ctx,uint64_t va,uint64_t size){
 intel_gen6_native *a=p;unsigned first,pages;
 return interval(a,ctx,va,size,&first,&pages)&&intel_gen6_ggtt_replace_scratch(&a->device->ggtt,first,pages,a->scratch);
}
static int save(void *p,uint32_t ctx,uint64_t va,uint64_t off,uint64_t size){
 intel_gen6_native *a=p;unsigned first,pages;
 return interval(a,ctx,va,size,&first,&pages)&&backing(a,off,size)&&a->ops.save(a->cookie,ctx,va,off,size);
}
static int load(void *p,uint32_t ctx,uint64_t va,uint64_t off,uint64_t size){
 intel_gen6_native *a=p;unsigned first,pages;
 return interval(a,ctx,va,size,&first,&pages)&&backing(a,off,size)&&a->ops.load(a->cookie,ctx,va,off,size);
}
static int run(void *p,uint32_t ctx,const uint32_t *words,unsigned count){
 intel_gen6_native *a=p;
 return ctx==a->context&&a->ops.run(a->cookie,ctx,words,count);
}
int intel_gen6_native_bind(struct gpu_native *n,intel_gen6_native *a,intel_gen6_device_ggtt *g,uint16_t id,uint32_t ctx,uint64_t dma,uint64_t size,uint64_t scratch,const intel_gen6_native_ops *ops,void *cookie){
 uint32_t pte;
 const uint64_t limit=1ULL<<36;
 static const struct gpu_mm_ops callbacks={map,unmap,save,load,run};
 if(!n||n->ready||!a||a->device||!g||!g->ggtt.ptes||!g->ggtt.invalidate||!g->ggtt.count||
 (id!=0x0102&&id!=0x0106&&id!=0x010a)||!ctx||!ops||!ops->save||!ops->load||!ops->run||
 !size||(size&4095)||size>(uint64_t)g->ggtt.count*4096||
 !intel_gen6_pte(dma,&pte)||size>limit-dma||!intel_gen6_pte(scratch,&pte)||
 (scratch>=dma&&scratch-dma<size))return 0;
 *a=(intel_gen6_native){g,*ops,cookie,dma,size,scratch,ctx};
 if(!gpu_native_bind(n,0x8086,id,size,&callbacks,a)){*a=(intel_gen6_native){0};return 0;}
 return 1;
}
