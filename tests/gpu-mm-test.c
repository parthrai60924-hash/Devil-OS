#include "gpu_mm.h"
#include <assert.h>
static unsigned maps,unmaps,saves,runs,last;
static int run_rc=1,map_rc=1,unmap_rc=1,save_rc=1,load_rc=1;
static int map(void *p,uint32_t c,uint64_t v,uint64_t o,uint64_t n){(void)p;(void)c;(void)v;(void)o;(void)n;maps++;return map_rc;}
static int unmap(void *p,uint32_t c,uint64_t v,uint64_t n){(void)p;(void)c;(void)v;(void)n;unmaps++;return unmap_rc;}
static int save(void *p,uint32_t c,uint64_t v,uint64_t o,uint64_t n){(void)p;(void)c;(void)v;(void)o;(void)n;saves++;return save_rc;}
static int load(void *p,uint32_t c,uint64_t v,uint64_t o,uint64_t n){(void)p;(void)c;(void)v;(void)o;(void)n;return load_rc;}
static int run(void *p,uint32_t c,const uint32_t *w,unsigned n){(void)p;assert(n==1&&w[0]==7);runs++;last=c;return run_rc;}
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
/* Clean rejection may be retried. Uncertain submission must retain
 * every object and queued reference and prohibit subsequent callbacks. */
static struct gpu_mm failure;
assert(gpu_mm_init(&failure,4096,&ops,0));
a=gpu_mm_alloc(&failure,1,0,4096);
assert(a&&gpu_mm_submit(&failure,0,1,a,0,&w,1));
run_rc=0;
assert(gpu_mm_step(&failure)==-1&&!gpu_mm_faulted(&failure));
assert(failure.queues[0].count==1&&failure.objects[a-1].pins==1);
run_rc=-1;
assert(gpu_mm_step(&failure)==-1&&gpu_mm_faulted(&failure));
assert(failure.queues[0].count==1&&failure.objects[a-1].pins==1);
unsigned prior=runs, prior_unmaps=unmaps;
assert(!gpu_mm_free(&failure,a)&&!gpu_mm_resident(&failure,a));
assert(!gpu_mm_alloc(&failure,2,4096,4096));
assert(!gpu_mm_submit(&failure,0,1,a,0,&w,1));
assert(gpu_mm_step(&failure)==-1&&runs==prior&&unmaps==prior_unmaps);
run_rc=1;
/* Uncertain mappings, unmaps, saves and loads must also quarantine. */
static struct gpu_mm failures[4];
for(unsigned k=0;k<4;k++){
 struct gpu_mm *f=&failures[k];
 assert(gpu_mm_init(f,4096,&ops,0));
 a=gpu_mm_alloc(f,1,0,4096);b=gpu_mm_alloc(f,2,0,4096);
 assert(a&&b);
 if(k==0){map_rc=-1;assert(!gpu_mm_resident(f,a));map_rc=1;}
 if(k==1){assert(gpu_mm_resident(f,a));unmap_rc=-1;assert(!gpu_mm_free(f,a));unmap_rc=1;assert(f->objects[a-1].resident);}
 if(k==2){assert(gpu_mm_resident(f,a));save_rc=-1;assert(!gpu_mm_resident(f,b));save_rc=1;assert(f->objects[a-1].resident);}
 if(k==3){load_rc=-1;assert(!gpu_mm_resident(f,a));load_rc=1;}
 assert(gpu_mm_faulted(f)&&!gpu_mm_free(f,a)&&gpu_mm_step(f)==-1);
}
return 0;}
