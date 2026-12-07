#ifndef DEVIL_GL_COMPAT_H
#define DEVIL_GL_COMPAT_H
#include "soft3d.h"
#define GL_COLOR_BUFFER_BIT 0x4000u
#define GL_DEPTH_BUFFER_BIT 0x0100u
#define GL_INVALID_ENUM 0x0500u
#define GL_INVALID_VALUE 0x0501u
#define GL_INVALID_OPERATION 0x0502u
typedef struct { soft3d_target *target; uint32_t clear_rgb,error; } devil_gl_context;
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
#endif
