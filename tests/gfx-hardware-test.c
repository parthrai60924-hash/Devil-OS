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
int gpu3d_resource_create(uint32_t id,uint32_t target,uint32_t format,uint32_t bind,uint32_t w,uint32_t h,uint32_t d,uint32_t a){return id&&target==2&&format==1&&bind==2&&w&&h&&d==1&&a==1;}
int gpu3d_buffer_upload(uint32_t c,uint32_t id,uint32_t cap,uint32_t off,uint32_t n){return c&&id&&n&&off<=cap&&n<=cap-off;}
int gpu3d_clear_rgba8(uint32_t c,uint32_t id,uint32_t s,unsigned color){return c&&id&&s&&color<=15;}
int gpu3d_readback(uint32_t c,uint32_t id,uint32_t w,uint32_t h){return c&&id&&w&&h;}
int gpu3d_shader_create(uint32_t c,uint32_t id,uint32_t stage,const char *s,unsigned n,unsigned t){return c&&id&&stage<=1&&s&&n&&t;}
int gpu3d_shader_bind(uint32_t c,uint32_t id,uint32_t stage){return c&&id&&stage<=1;}
int gpu3d_triangle_state(uint32_t c,uint32_t state,uint32_t v){return c&&state&&v;}
int gpu3d_draw_triangle(uint32_t c){return c!=0;}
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
    gfx_hw_resource target={0};
    assert(!gfx_hw_close(&c));
    assert(!gfx_hw_target(&c,&target,4,8192,33,33));
    assert(gfx_hw_target(&c,&target,4,8192,16,16));
    assert(gfx_hw_upload(&c,&r,0,48)&&!gfx_hw_upload(&c,&r,60,8));
    assert(!gfx_hw_clear(&other,&target,10,9));
    assert(gfx_hw_clear(&c,&target,10,9));
    assert(gfx_hw_shader(&c,11,0,"x",2,1));
    assert(gfx_hw_triangle(&c,&target,&r,20,11,12));
    assert(gfx_hw_readback(&c,&target));
    assert(gfx_hw_release(&c,&target));
    assert(gfx_hw_release(&c,&r)&&!r.created);
    assert(gfx_hw_close(&other)&&gfx_hw_close(&c));
    return 0;
}
