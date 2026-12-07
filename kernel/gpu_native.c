#include "gpu_native.h"
int gpu_native_bind(struct gpu_native *n,uint16_t vendor,uint16_t device,uint64_t size,const struct gpu_mm_ops *ops,void *cookie){
 if(!n||n->ready||!device||device==0xffff||(vendor!=0x8086&&vendor!=0x1002&&vendor!=0x10de))return 0;
 if(!gpu_mm_init(&n->mm,size,ops,cookie))return 0;
 n->vendor=vendor;n->device=device;n->ready=1;return 1;
}
int gpu_native_submit(struct gpu_native *n,unsigned q,uint32_t ctx,unsigned id,unsigned priority,const uint32_t *words,unsigned count){
 return n&&n->ready&&gpu_mm_submit(&n->mm,q,ctx,id,priority,words,count);
}
int gpu_native_poll(struct gpu_native *n){return n&&n->ready?gpu_mm_step(&n->mm):-1;}
