#ifndef DEVIL_GPU3D_H
#define DEVIL_GPU3D_H
#include <stdint.h>
/* Single boot-time owner, serialized caller, no interrupt-context calls. */
int gpu3d_init(void);
const char *gpu3d_status(void);
int gpu3d_context_create(uint32_t ctx);
int gpu3d_context_destroy(uint32_t ctx);
int gpu3d_resource_create(uint32_t resource, uint32_t target, uint32_t format,
                         uint32_t bind, uint32_t width, uint32_t height,
                         uint32_t depth, uint32_t array_size);
int gpu3d_resource_attach(uint32_t ctx, uint32_t resource);
int gpu3d_resource_detach(uint32_t ctx, uint32_t resource);
int gpu3d_resource_unref(uint32_t resource);
int gpu3d_submit(uint32_t ctx, const uint32_t *words, unsigned count);
/* Dedicated single-page RGBA8 render target backing and readback. */
int gpu3d_backing_attach(uint32_t resource,uint64_t physical,uint32_t bytes);
int gpu3d_backing_detach(uint32_t resource);
int gpu3d_readback(uint32_t ctx,uint32_t resource,uint32_t width,uint32_t height);
int gpu3d_clear_rgba8(uint32_t ctx,uint32_t resource,uint32_t surface,unsigned color);
/* Query/copy cached legacy VirGL capset; returns bytes or zero. */
unsigned gpu3d_get_caps(uint32_t *id,uint32_t *version,void *buffer,unsigned capacity);
/* Buffer upload uses caller-populated, attached single-page backing.
 * Capacity must match actual backing; bind offsets must be in resource bounds. */
int gpu3d_buffer_create(uint32_t id,uint32_t bytes,int index);
int gpu3d_buffer_upload(uint32_t ctx,uint32_t id,uint32_t capacity,uint32_t offset,uint32_t bytes);
int gpu3d_vertex_bind(uint32_t ctx,uint32_t id,uint32_t stride,uint32_t offset);
int gpu3d_index_bind(uint32_t ctx,uint32_t id,uint32_t size,uint32_t offset);
/* TGSI text length includes NUL; stage 0 vertex, 1 fragment.
 * Caller owns handles and must unbind before destroying. Host execution
 * requires a configured draw pipeline; successful submission alone is not proof. */
int gpu3d_shader_create(uint32_t ctx,uint32_t id,uint32_t stage,const char *text,unsigned bytes,unsigned tokens);
int gpu3d_shader_bind(uint32_t ctx,uint32_t id,uint32_t stage);
int gpu3d_shader_destroy(uint32_t ctx,uint32_t id);
int gpu3d_shader_constants(uint32_t ctx,uint32_t stage,uint32_t slot,const uint32_t *data,unsigned count);
/* Fixed 16x16 non-indexed triangle pipeline. */
int gpu3d_triangle_state(uint32_t ctx,uint32_t base,uint32_t vertex);
int gpu3d_draw_triangle(uint32_t ctx);

/* BGRA8, level zero, tightly packed, maximum 4096 bytes. Caller owns
 * DMA backing, context attachment and serialization. Capacity is actual
 * attached backing size; dimensions must match the created resource. */
int gpu3d_texture_create(uint32_t id,uint32_t width,uint32_t height);
int gpu3d_texture_upload(uint32_t ctx,uint32_t id,uint32_t width,uint32_t height,uint32_t capacity);

/* Single fragment sampler at slot zero. Bind zero/zero before destroying.
 * The texture must remain attached and alive while its view exists. */
int gpu3d_sampler_view_create(uint32_t ctx,uint32_t view,uint32_t texture);
int gpu3d_sampler_create(uint32_t ctx,uint32_t sampler,int linear);
int gpu3d_sampler_bind(uint32_t ctx,uint32_t view,uint32_t sampler);
int gpu3d_sampler_destroy(uint32_t ctx,uint32_t view,uint32_t sampler);
/* General draw helpers: legacy PIPE primitive modes 0 through 6. */
int gpu3d_viewport_set(uint32_t ctx,const uint32_t scale[3],const uint32_t translate[3]);
int gpu3d_draw_arrays(uint32_t ctx,uint32_t mode,uint32_t first,uint32_t count);
/* Bind and draw 8/16/32-bit indices; capacity is actual buffer size.
 * Caller validates referenced vertices and keeps resources alive. */
int gpu3d_draw_indexed(uint32_t ctx,uint32_t id,uint32_t size,uint32_t offset,
    uint32_t capacity,uint32_t mode,uint32_t first,uint32_t count);
/* Legacy pipeline state types; payload excludes the object handle.
 * Caller validates wire fields against host caps, owns resource lifetimes,
 * and unbinds objects before destruction. */
enum { GPU3D_STATE_BLEND=1, GPU3D_STATE_RASTERIZER=2,
       GPU3D_STATE_DEPTH_STENCIL_ALPHA=3, GPU3D_STATE_VERTEX_ELEMENTS=5 };
int gpu3d_state_create(uint32_t ctx,unsigned type,uint32_t handle,
                       const uint32_t *payload,unsigned count);
int gpu3d_state_bind(uint32_t ctx,unsigned type,uint32_t handle);
int gpu3d_state_destroy(uint32_t ctx,unsigned type,uint32_t handle);
int gpu3d_surface_create(uint32_t ctx,uint32_t handle,uint32_t resource,
                         uint32_t format,uint32_t level,uint32_t layers);
int gpu3d_surface_destroy(uint32_t ctx,uint32_t handle);
int gpu3d_framebuffer_bind(uint32_t ctx,uint32_t depth,
                           const uint32_t *colors,unsigned count);
/* Each triple is stride, byte offset, resource handle. */
int gpu3d_vertex_buffers_bind(uint32_t ctx,const uint32_t *triples,unsigned count);
#endif
