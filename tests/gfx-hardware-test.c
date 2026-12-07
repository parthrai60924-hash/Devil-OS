#include <assert.h>
#include "gfx_hardware.h"
static int failure, calls;
int gpu3d_init(void){return 1;}
int gpu3d_context_create(uint32_t id){return id!=0;}
int gpu3d_context_destroy(uint32_t id){return id!=0;}
int gpu3d_buffer_create(uint32_t id,uint32_t bytes,int index){(void)index;return id&&bytes;}
int gpu3d_backing_attach(uint32_t id,uint64_t p,uint32_t n){return id&&p&&n;}
int gpu3d_resource_attach(uint32_t c,uint32_t id){return c&&id&&failure!=1;}
int gpu3d_resource_detach(uint32_t c,uint32_t id){return c&&id&&failure!=2;}
int gpu3d_backing_detach(uint32_t id){return id!=0;}
int gpu3d_resource_unref(uint32_t id){return id!=0;}
int gpu3d_submit(uint32_t c,const uint32_t *w,unsigned n){calls++;return c&&w&&n;}
int main(void){
    gfx_hw_context c={0},other={0};
    gfx_hw_resource r={0};
    uint32_t w=1;
    assert(!gfx_hw_submit(&c,&w,1));
    assert(gfx_hw_open(&c,1)&&!gfx_hw_open(&c,1));
    assert(gfx_hw_open(&other,2));
    assert(!gfx_hw_buffer(&c,&r,3,4097,64,0));
    failure=1;
    assert(!gfx_hw_buffer(&c,&r,3,4096,64,0)&&!r.created);
    failure=0;
    assert(gfx_hw_buffer(&c,&r,3,4096,64,0));
    assert(!gfx_hw_release(&other,&r));
    failure=2;
    assert(!gfx_hw_release(&c,&r)&&r.attached&&r.backed);
    failure=0;
    assert(gfx_hw_submit(&c,&w,1)&&calls==1);
    assert(gfx_hw_release(&c,&r)&&!r.created);
    assert(gfx_hw_close(&other)&&gfx_hw_close(&c));
    return 0;
}
