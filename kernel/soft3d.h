#ifndef DEVIL_SOFT3D_H
#define DEVIL_SOFT3D_H
#include <stdint.h>
#include <stddef.h>
/* Native CPU rasterizer, RGB888 in low 24 bits. Integer coordinates and
 * depth, affine UV/color interpolation; no floating point/SIMD required.
 * Vertex callbacks transform into screen space, fragment callbacks shade
 * interpolated color and nearest sampled texture. Not GLSL/SPIR-V. */
typedef struct {int32_t x,y,z,u,v;uint32_t rgb;} soft3d_vertex;
typedef struct {uint32_t *color,*depth;unsigned width,height;size_t capacity;} soft3d_target;
typedef struct {const uint32_t *pixels;unsigned width,height;size_t capacity;} soft3d_texture;
typedef int (*soft3d_vs)(void *,const soft3d_vertex *,soft3d_vertex *);
typedef uint32_t (*soft3d_fs)(void *,uint32_t,uint32_t);
typedef struct {soft3d_vs vertex;soft3d_fs fragment;void *uniforms;const soft3d_texture *texture;} soft3d_pipeline;
int soft3d_clear(soft3d_target *,uint32_t);
int soft3d_draw(soft3d_target *,const soft3d_pipeline *,const soft3d_vertex *,size_t,const uint16_t *,size_t);
uint32_t soft3d_modulate(void *,uint32_t,uint32_t);
int soft3d_demo(uint32_t *,uint32_t *,size_t);
#endif
