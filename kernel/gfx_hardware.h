#ifndef DEVIL_GFX_HARDWARE_H
#define DEVIL_GFX_HARDWARE_H
#include "gpu3d.h"
/* Experimental privileged VirGL API. Caller serializes all GPU access,
 * owns unique nonzero IDs and keeps DMA pages pinned until close succeeds.
 * Not an OpenGL/Vulkan ABI. No implicit CPU fallback for GPU commands. */
typedef struct { uint32_t id; unsigned live; } gfx_hw_context;
typedef struct { uint32_t id,owner; unsigned created,backed,attached; } gfx_hw_resource;
static inline int gfx_hw_open(gfx_hw_context *c,uint32_t id){
    if(!c||c->live||!id||!gpu3d_init()||!gpu3d_context_create(id))return 0;
    c->id=id;c->live=1;return 1;
}
static inline int gfx_hw_close(gfx_hw_context *c){
    if(!c||!c->live||!gpu3d_context_destroy(c->id))return 0;
    c->live=0;return 1;
}
/* Release all resources before closing their context. On failure retain
 * ownership flags so caller can retry cleanup; never free backing early. */
static inline int gfx_hw_release(gfx_hw_context *c,gfx_hw_resource *r){
    if(!c||!c->live||!r||!r->created||r->owner!=c->id)return 0;
    if(r->attached){if(!gpu3d_resource_detach(c->id,r->id))return 0;r->attached=0;}
    if(r->backed){if(!gpu3d_backing_detach(r->id))return 0;r->backed=0;}
    if(!gpu3d_resource_unref(r->id))return 0;
    r->created=0;r->owner=0;r->id=0;return 1;
}
static inline int gfx_hw_buffer(gfx_hw_context *c,gfx_hw_resource *r,uint32_t id,uint64_t physical,uint32_t bytes,int index){
    if(!c||!c->live||!r||r->created||!id||!physical||(physical&4095)||!bytes||bytes>4096||physical>UINT64_MAX-bytes)return 0;
    if(!gpu3d_buffer_create(id,bytes,index))return 0;
    r->id=id;r->owner=c->id;r->created=1;r->backed=0;r->attached=0;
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
#endif
