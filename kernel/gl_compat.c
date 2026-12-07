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

const unsigned char *glGetString(unsigned name){
    if(!current)return 0;
    switch(name){
    case GL_VENDOR:return (const unsigned char *)"DEVIL-OS";
    case GL_RENDERER:return (const unsigned char *)"Experimental CPU RGB renderer";
    case GL_VERSION:return (const unsigned char *)"0.0 DEVIL experimental subset";
    case GL_EXTENSIONS:return (const unsigned char *)"";
    default:error(GL_INVALID_ENUM);return 0;
    }
}
void glFlush(void){/* CPU operations are synchronous. */}
void glFinish(void){/* CPU operations are synchronous. */}
int devil_gl_read_rgb(unsigned x,unsigned y,unsigned w,unsigned h,unsigned char *out,size_t cap){
    if(!current)return 0;
    soft3d_target *t=current->target;
    if(!t || !t->color || !t->width || !t->height || t->width>t->capacity/t->height){error(GL_INVALID_OPERATION);return 0;}
    if(x>t->width || y>t->height || w>t->width-x || h>t->height-y){error(GL_INVALID_VALUE);return 0;}
    if(!w || !h)return 1;
    if(!out || (size_t)w>cap/3/h){error(GL_INVALID_VALUE);return 0;}
    size_t k=0;
    for(unsigned j=0;j<h;j++)for(unsigned i=0;i<w;i++){
        uint32_t p=t->color[(size_t)(t->height-1-y-j)*t->width+x+i];
        out[k++]=(unsigned char)(p>>16);out[k++]=(unsigned char)(p>>8);out[k++]=(unsigned char)p;
    }
    return 1;
}
