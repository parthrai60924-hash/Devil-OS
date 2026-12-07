#include "gl_compat.h"
static devil_gl_context *current;
int devil_gl_make_current(devil_gl_context *ctx){
    if(ctx && !ctx->target)return 0;
    current=ctx;return 1;
}
static void error(unsigned e){if(current && !current->error)current->error=e;}
static unsigned channel(float v){if(!(v>0))return 0;if(v>=1)return 255;return (unsigned)(v*255.0f+0.5f);}
void glClearColor(float r,float g,float b,float a){
    (void)a;if(current)current->clear_rgb=(channel(r)<<16)|(channel(g)<<8)|channel(b);
}
void glClear(unsigned mask){
    if(!current)return;
    if(mask & ~(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT)){error(GL_INVALID_VALUE);return;}
    soft3d_target *t=current->target;
    if(!t || !t->width || !t->height || t->width>t->capacity/t->height){error(GL_INVALID_OPERATION);return;}
    if(((mask&GL_COLOR_BUFFER_BIT)&&!t->color)||((mask&GL_DEPTH_BUFFER_BIT)&&!t->depth)){error(GL_INVALID_OPERATION);return;}
    size_t n=(size_t)t->width*t->height;
    for(size_t i=0;i<n;i++){if(mask&GL_COLOR_BUFFER_BIT)t->color[i]=current->clear_rgb;if(mask&GL_DEPTH_BUFFER_BIT)t->depth[i]=UINT32_MAX;}
}
unsigned glGetError(void){if(!current)return 0;unsigned e=current->error;current->error=0;return e;}
