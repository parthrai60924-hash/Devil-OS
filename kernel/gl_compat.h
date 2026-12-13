#ifndef DEVIL_GL_COMPAT_H
#define DEVIL_GL_COMPAT_H
#include "soft3d.h"
#define GL_COLOR_BUFFER_BIT 0x4000u
#define GL_DEPTH_BUFFER_BIT 0x0100u
#define GL_INVALID_ENUM 0x0500u
#define GL_INVALID_VALUE 0x0501u
#define GL_INVALID_OPERATION 0x0502u
/* Software RGB8 expression compiler. NULL restores interpolated color. */
#define DEVIL_GL_OPS 96
typedef struct { char kind; unsigned char a,b; float literal; } devil_gl_op;
typedef struct {
    unsigned constant;
    uint32_t rgb;
    unsigned count;
    unsigned char output[3];
    devil_gl_op ops[DEVIL_GL_OPS];
} devil_gl_fragment;
int devil_gl_compile_fragment(const char *,devil_gl_fragment *);
void devil_gl_use_fragment(const devil_gl_fragment *);
typedef struct { soft3d_target *target; uint32_t clear_rgb,error; const soft3d_vertex *vertices; size_t vertex_count; devil_gl_fragment fragment; } devil_gl_context;
int devil_gl_make_current(devil_gl_context *ctx);
void glClearColor(float r,float g,float b,float a);
void glClear(unsigned mask);
unsigned glGetError(void);
#define GL_VENDOR 0x1F00u
#define GL_RENDERER 0x1F01u
#define GL_VERSION 0x1F02u
#define GL_EXTENSIONS 0x1F03u
#define GL_RGB 0x1907u
#define GL_UNSIGNED_BYTE 0x1401u
const unsigned char *glGetString(unsigned name);
void glFlush(void);
void glFinish(void);
/* Bounded native RGB readback; rows are tightly packed, bottom-up.
 * This is a DEVIL extension, not the standard glReadPixels ABI. */
int devil_gl_read_rgb(unsigned x,unsigned y,unsigned w,unsigned h,
                      unsigned char *out,size_t capacity);
#define GL_POINTS 0x0000u
#define GL_LINES 0x0001u
#define GL_LINE_LOOP 0x0002u
#define GL_LINE_STRIP 0x0003u
#define GL_TRIANGLES 0x0004u
#define GL_TRIANGLE_STRIP 0x0005u
#define GL_TRIANGLE_FAN 0x0006u
#define GL_UNSIGNED_SHORT 0x1403u
/* Native pretransformed vertex source; caller retains storage. */
int devil_gl_vertices(const soft3d_vertex *v,size_t n);
void glDrawArrays(unsigned mode,int first,int count);
void glDrawElements(unsigned mode,int count,unsigned type,const void *indices);
#endif
