#include "gl_compat.h"
#include <assert.h>
int main(void){
 uint32_t color[4]={0},depth[4]={0};soft3d_target t={color,depth,2,2,4};devil_gl_context a={.target=&t},b={.target=&t};
 assert(devil_gl_make_current(&a));glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);assert(color[3]==0xff0000&&depth[3]==0);
 glClear(GL_DEPTH_BUFFER_BIT);assert(depth[3]==UINT32_MAX);glClear(1);assert(glGetError()==GL_INVALID_VALUE&&glGetError()==0);
 assert(devil_gl_make_current(&b));glClear(GL_COLOR_BUFFER_BIT);assert(color[3]==0);assert(devil_gl_make_current(&a));glClear(GL_COLOR_BUFFER_BIT);assert(color[3]==0xff0000);assert(glGetString(GL_VENDOR)!=0);assert(glGetString(0)==0);assert(glGetError()==GL_INVALID_ENUM);
 unsigned char pixels[12]={0};assert(devil_gl_read_rgb(0,0,2,2,pixels,sizeof pixels));assert(pixels[0]==255&&pixels[1]==0&&pixels[2]==0);
 assert(!devil_gl_read_rgb(0,0,2,2,pixels,11));assert(glGetError()==GL_INVALID_VALUE);
 assert(!devil_gl_read_rgb(2,0,1,1,pixels,sizeof pixels));assert(glGetError()==GL_INVALID_VALUE);
 soft3d_vertex v[]={{0,0,1,0,0,0x00ff00},{2,0,1,0,0,0x00ff00},{0,2,1,0,0,0x00ff00},{2,2,1,0,0,0x00ff00}};
 assert(devil_gl_vertices(v,4));glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 glDrawArrays(GL_TRIANGLES,0,3);assert(glGetError()==0&&color[0]==0x00ff00);
 glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glDrawArrays(GL_TRIANGLE_STRIP,0,4);assert(color[3]==0x00ff00);
 uint16_t idx[]={0,1,2};glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_SHORT,idx);assert(color[0]==0x00ff00);
 idx[2]=9;glDrawElements(GL_TRIANGLES,3,GL_UNSIGNED_SHORT,idx);assert(glGetError()==GL_INVALID_OPERATION);
 glDrawArrays(GL_TRIANGLES,3,3);assert(glGetError()==GL_INVALID_VALUE);
 uint32_t pc[25],pd[25];soft3d_target pt={pc,pd,5,5,25};devil_gl_context point={.target=&pt};
 soft3d_vertex pv[]={{0,0,10,0,0,0xff0000},{4,0,10,0,0,0x0000ff},{4,4,10,0,0,0x0000ff},{0,0,20,0,0,0xffffff},{-2,2,1,0,0,0x00ff00},{2,2,1,0,0,0x00ff00}};
 assert(devil_gl_make_current(&point)&&devil_gl_vertices(pv,6));glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 glDrawArrays(GL_POINTS,0,1);assert(pc[0]==0xff0000&&pd[0]==10);
 glDrawArrays(GL_POINTS,3,1);assert(pc[0]==0xff0000);
 glDrawArrays(GL_LINES,0,2);assert(pc[2]==0x7f007f&&pc[4]==0x0000ff);
 glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glDrawArrays(GL_LINE_STRIP,0,3);assert(pc[14]==0x0000ff&&pc[12]==0);
 glDrawArrays(GL_LINE_LOOP,0,3);assert(pc[12]!=0);
 uint16_t li[]={4,5};glDrawElements(GL_LINES,2,GL_UNSIGNED_SHORT,li);assert(pc[10]==0x00ff00&&pc[12]==0x00ff00);
 assert(glGetError()==0);
 devil_gl_fragment f;
 assert(devil_gl_compile_fragment("void main(void){ gl_FragColor = vec4(.5,1.,0.0,1.0); }",&f));
 assert(f.constant && f.rgb==0x80ff00);
 assert(!devil_gl_compile_fragment("void main(){gl_FragColor=vec4(1.0);} extra",&f));
 assert(!devil_gl_compile_fragment("voidmain(){gl_FragColor=gl_Color;}",&f));
 assert(!devil_gl_compile_fragment("void main(){gl_FragColor=vec4(1.,0.);}",&f));
 devil_gl_use_fragment(&f);
 for(unsigned mode=0;mode<=4;mode+=2){
  glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  glDrawArrays(mode,0,3);
  assert(pc[0]==0x80ff00 && !glGetError());
 }
 assert(devil_gl_compile_fragment("void main(){gl_FragColor=gl_Color;}",&f));
 devil_gl_use_fragment(&f);
 glClear(GL_DEPTH_BUFFER_BIT);glDrawArrays(GL_POINTS,0,1);assert(pc[0]==0xff0000);
 assert(devil_gl_compile_fragment("void main(){/* tint */ gl_FragColor=vec4(gl_Color.bgr * .5 + vec3(.25,0.,0.),1.);}",&f));
 assert(!f.constant);
 assert(!devil_gl_compile_fragment("void main(){gl_FragColor=gl_Color.rgbaq;}",&f));
 assert(!devil_gl_compile_fragment("void main(){gl_FragColor=vec2(.5)+vec3(.5);}",&f));
 assert(!devil_gl_compile_fragment("void main(){gl_FragColor=gl_Color;}/*",&f));
 devil_gl_use_fragment(&f);
 for(unsigned mode=0;mode<=4;mode+=2){
  glClear(GL_DEPTH_BUFFER_BIT);
  glDrawArrays(mode,0,3);
  assert(pc[0]==(mode==GL_TRIANGLES?0x4f0070u:0x400080u) && !glGetError());
 }
 assert(devil_gl_compile_fragment("void main(){gl_FragColor=vec4(1.-.25*2.,(.5+.5)/2.,-.5,1.);}",&f));
 assert(f.constant && f.rgb==0x808000);
 assert(!devil_gl_compile_fragment("void main(){gl_FragColor=vec4(------------------------------.5);}",&f));
 assert(f.constant && f.rgb==0x808000);
 glFlush();glFinish();assert(devil_gl_make_current(0));assert(!glGetString(GL_VENDOR));return 0;
}
