#include "gpu_mm.h"
#include <assert.h>
static unsigned maps,unmaps,saves,runs,last;
static int map(void *p,uint32_t c,uint64_t v,uint64_t o,uint64_t n){(void)p;(void)c;(void)v;(void)o;(void)n;maps++;return 1;}
static int unmap(void *p,uint32_t c,uint64_t v,uint64_t n){(void)p;(void)c;(void)v;(void)n;unmaps++;return 1;}
static int save(void *p,uint32_t c,uint64_t v,uint64_t o,uint64_t n){(void)p;(void)c;(void)v;(void)o;(void)n;saves++;return 1;}
static int load(void *p,uint32_t c,uint64_t v,uint64_t o,uint64_t n){(void)p;(void)c;(void)v;(void)o;(void)n;return 1;}
static int run(void *p,uint32_t c,const uint32_t *w,unsigned n){(void)p;assert(n==1&&w[0]==7);runs++;last=c;return 1;}
int main(void){static struct gpu_mm m;struct gpu_mm_ops ops={map,unmap,save,load,run};assert(gpu_mm_init(&m,8192,&ops,0));
unsigned a=gpu_mm_alloc(&m,1,0,4096),b=gpu_mm_alloc(&m,2,0,4096),c=gpu_mm_alloc(&m,3,0,4096);
assert(a&&b&&c&&!gpu_mm_alloc(&m,1,0,4096));assert(gpu_mm_resident(&m,a)&&gpu_mm_resident(&m,b)&&gpu_mm_resident(&m,c));assert(saves==1&&unmaps==1&&maps==3);
uint32_t w=7;assert(gpu_mm_submit(&m,0,2,b,0,&w,1));assert(gpu_mm_submit(&m,1,3,c,3,&w,1));assert(!gpu_mm_free(&m,c));assert(gpu_mm_step(&m)==1&&last==3);assert(gpu_mm_step(&m)==1&&last==2);assert(!gpu_mm_step(&m)&&runs==2);assert(gpu_mm_free(&m,b));
/* Both queued objects fit individually, but not simultaneously. A queued
 * reference to the resident object must not prevent the earlier job running. */
assert(gpu_mm_init(&m,4096,&ops,0));
a=gpu_mm_alloc(&m,1,0,4096);b=gpu_mm_alloc(&m,2,0,4096);
assert(a&&b&&gpu_mm_resident(&m,a));
assert(gpu_mm_submit(&m,0,2,b,0,&w,1));
assert(gpu_mm_submit(&m,0,1,a,0,&w,1));
assert(!gpu_mm_free(&m,a)&&!gpu_mm_free(&m,b));
assert(gpu_mm_step(&m)==1&&last==2);
assert(gpu_mm_step(&m)==1&&last==1);
assert(!gpu_mm_step(&m)&&gpu_mm_free(&m,a)&&gpu_mm_free(&m,b));
return 0;}
