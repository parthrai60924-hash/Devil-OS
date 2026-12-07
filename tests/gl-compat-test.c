#include "gl_compat.h"
#include <assert.h>
int main(void){
 uint32_t color[4]={0},depth[4]={0};soft3d_target t={color,depth,2,2,4};devil_gl_context a={&t,0,0},b={&t,0,0};
 assert(devil_gl_make_current(&a));glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);assert(color[3]==0xff0000&&depth[3]==0);
 glClear(GL_DEPTH_BUFFER_BIT);assert(depth[3]==UINT32_MAX);glClear(1);assert(glGetError()==GL_INVALID_VALUE&&glGetError()==0);
 assert(devil_gl_make_current(&b));glClear(GL_COLOR_BUFFER_BIT);assert(color[3]==0);assert(devil_gl_make_current(&a));glClear(GL_COLOR_BUFFER_BIT);assert(color[3]==0xff0000);assert(glGetString(GL_VENDOR)!=0);assert(glGetString(0)==0);assert(glGetError()==GL_INVALID_ENUM);
 unsigned char pixels[12]={0};assert(devil_gl_read_rgb(0,0,2,2,pixels,sizeof pixels));assert(pixels[0]==255&&pixels[1]==0&&pixels[2]==0);
 assert(!devil_gl_read_rgb(0,0,2,2,pixels,11));assert(glGetError()==GL_INVALID_VALUE);
 assert(!devil_gl_read_rgb(2,0,1,1,pixels,sizeof pixels));assert(glGetError()==GL_INVALID_VALUE);
 glFlush();glFinish();assert(devil_gl_make_current(0));assert(!glGetString(GL_VENDOR));return 0;
}
