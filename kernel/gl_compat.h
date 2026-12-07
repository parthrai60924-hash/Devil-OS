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
#endif
