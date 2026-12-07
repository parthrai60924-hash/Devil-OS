#ifndef DEVIL_GFX_HARDWARE_H
#define DEVIL_GFX_HARDWARE_H
#include "gpu3d.h"
/* Experimental privileged VirGL API. Caller serializes all GPU access,
 * owns unique nonzero IDs and keeps DMA pages pinned until close succeeds.
 * Not an OpenGL/Vulkan ABI. No implicit CPU fallback for GPU commands. */
typedef struct { uint32_t id; unsigned live,resources; } gfx_hw_context;
typedef struct { uint32_t id,owner; unsigned created,backed,attached; uint32_t bytes,width,height; } gfx_hw_resource;
static inline int gfx_hw_open(gfx_hw_context *c,uint32_t id){
    if(!c||c->live||!id||!gpu3d_init()||!gpu3d_context_create(id))return 0;
    c->id=id;c->live=1;c->resources=0;return 1;
}
static inline int gfx_hw_close(gfx_hw_context *c){
    if(!c||!c->live||c->resources||!gpu3d_context_destroy(c->id))return 0;
    c->live=0;return 1;
}
/* Release all resources before closing their context. On failure retain
 * ownership flags so caller can retry cleanup; never free backing early. */
static inline int gfx_hw_release(gfx_hw_context *c,gfx_hw_resource *r){
    if(!c||!c->live||!r||!r->created||r->owner!=c->id)return 0;
    if(r->attached){if(!gpu3d_resource_detach(c->id,r->id))return 0;r->attached=0;}
    if(r->backed){if(!gpu3d_backing_detach(r->id))return 0;r->backed=0;}
    if(!gpu3d_resource_unref(r->id))return 0;
    r->created=0;r->owner=0;r->id=0;c->resources--;return 1;
}
static inline int gfx_hw_buffer(gfx_hw_context *c,gfx_hw_resource *r,uint32_t id,uint64_t physical,uint32_t bytes,int index){
    if(!c||!c->live||!r||r->created||!id||!physical||(physical&4095)||!bytes||bytes>4096||physical>UINT64_MAX-bytes)return 0;
    if(!gpu3d_buffer_create(id,bytes,index))return 0;
    r->id=id;r->owner=c->id;r->created=1;r->backed=0;r->attached=0;r->bytes=bytes;r->width=0;r->height=0;c->resources++;
    if(!gpu3d_backing_attach(id,physical,bytes))goto fail;
    r->backed=1;
    if(!gpu3d_resource_attach(c->id,id))goto fail;
    r->attached=1;return 1;
fail:
    (void)gfx_hw_release(c,r);return 0;
}
static inline int gfx_hw_submit(gfx_hw_context *c,const uint32_t *words,unsigned count){
    return c&&c->live&&gpu3d_submit(c->id,words,count);
}
/* One pinned page, BGRA8, legacy VirGL. IDs are caller-owned.
 * Surface and shader IDs must be unique within their context. */
static inline int gfx_hw_target(gfx_hw_context *c,gfx_hw_resource *r,uint32_t id,uint64_t physical,uint32_t w,uint32_t h){
    if(!c||!c->live||!r||r->created||!id||!physical||(physical&4095)||!w||!h||w>1024||h>1024||w*h>1024||physical>UINT64_MAX-w*h*4)return 0;
    if(!gpu3d_resource_create(id,2,1,2,w,h,1,1))return 0;
    r->id=id;r->owner=c->id;r->created=1;r->backed=0;r->attached=0;
    r->width=w;r->height=h;r->bytes=w*h*4;c->resources++;
    if(!gpu3d_backing_attach(id,physical,r->bytes))goto fail;
    r->backed=1;
    if(!gpu3d_resource_attach(c->id,id))goto fail;
    r->attached=1;return 1;
fail:
    (void)gfx_hw_release(c,r);return 0;
}
static inline int gfx_hw_owned(const gfx_hw_context *c,const gfx_hw_resource *r){
    return c&&c->live&&r&&r->created&&r->backed&&r->attached&&r->owner==c->id;
}
static inline int gfx_hw_upload(gfx_hw_context *c,gfx_hw_resource *r,uint32_t offset,uint32_t bytes){
    return gfx_hw_owned(c,r)&&!r->width&&gpu3d_buffer_upload(c->id,r->id,r->bytes,offset,bytes);
}
static inline int gfx_hw_clear(gfx_hw_context *c,gfx_hw_resource *r,uint32_t surface,unsigned color){
    return gfx_hw_owned(c,r)&&r->width&&gpu3d_clear_rgba8(c->id,r->id,surface,color);
}
static inline int gfx_hw_readback(gfx_hw_context *c,gfx_hw_resource *r){
    return gfx_hw_owned(c,r)&&r->width&&gpu3d_readback(c->id,r->id,r->width,r->height);
}
/* Fixed 16x16 triangle pipeline; caller prepares float4 vertices in the
 * uploaded buffer, binds the target via clear, and supplies TGSI shaders.
 * State and shader lifetime is bounded by context destruction. */
static inline int gfx_hw_triangle(gfx_hw_context *c,gfx_hw_resource *target,gfx_hw_resource *vertex,uint32_t state,uint32_t vs,uint32_t fs){
    return gfx_hw_owned(c,target)&&gfx_hw_owned(c,vertex)&&target->width==16&&target->height==16&&!vertex->width&&vertex->bytes>=48&&vs&&fs&&gpu3d_shader_bind(c->id,vs,0)&&gpu3d_shader_bind(c->id,fs,1)&&gpu3d_triangle_state(c->id,state,vertex->id)&&gpu3d_draw_triangle(c->id);
}
static inline int gfx_hw_shader(gfx_hw_context *c,uint32_t id,uint32_t stage,const char *text,unsigned bytes,unsigned tokens){
    return c&&c->live&&gpu3d_shader_create(c->id,id,stage,text,bytes,tokens);
}
#endif
