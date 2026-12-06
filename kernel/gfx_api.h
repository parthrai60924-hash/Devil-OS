#ifndef DEVIL_GFX_API_H
#define DEVIL_GFX_API_H
#include "soft3d.h"
/* Native experimental graphics API, NOT OpenGL or Vulkan ABI.
 * Synchronous CPU execution, borrowed immutable texture/uniform storage.
 * Context and command list must be initialized by caller before use.
 * No concurrent use, no user-space pointer validation. */
enum { GFX_MAX_VERTICES=192,GFX_MAX_COMMANDS=16 };
typedef struct {
    soft3d_target *target;
    const soft3d_pipeline *pipeline;
    soft3d_vertex vertices[GFX_MAX_VERTICES];
    unsigned count,recording;
} gfx_immediate;
int gfx_begin(gfx_immediate *,soft3d_target *,const soft3d_pipeline *);
int gfx_vertex(gfx_immediate *,const soft3d_vertex *);
int gfx_end(gfx_immediate *);
typedef struct {unsigned kind,first,count;uint32_t color;const soft3d_pipeline *pipeline;} gfx_command;
typedef struct {
    gfx_command commands[GFX_MAX_COMMANDS];soft3d_vertex vertices[GFX_MAX_VERTICES];
    unsigned count,used,state;
} gfx_list;
int gfx_list_begin(gfx_list *);
int gfx_list_clear(gfx_list *,uint32_t);
int gfx_list_triangles(gfx_list *,const soft3d_pipeline *,const soft3d_vertex *,unsigned);
int gfx_list_end(gfx_list *);
int gfx_list_execute(const gfx_list *,soft3d_target *);
#endif
