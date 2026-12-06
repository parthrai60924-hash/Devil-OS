#include <assert.h>
#include <string.h>
#include "soft3d.h"
static int vs(void *u,const soft3d_vertex *in,soft3d_vertex *out){*out=*in;out->x+=*(int *)u;return 1;}
static uint32_t fs(void *u,uint32_t a,uint32_t b){(void)u;return soft3d_modulate(0,a,b);}
int main(void){
    uint32_t rgb[4096],z[4096];
    assert(soft3d_demo(rgb,z,4096));
    soft3d_target t={rgb,z,64,64,4096};
    soft3d_vertex v[]={{0,0,20,65535,65535,0xffffff},{32,0,20,65535,65535,0xffffff},{0,32,20,65535,65535,0xffffff}};
    const uint16_t idx[]={0,1,2},bad[]={0,1,3},reverse[]={2,1,0};
    const uint32_t tex[]={0xff0000,0x00ff00,0x0000ff,0xffaa55};
    soft3d_texture tex0={tex,2,2,4};int offset=8;
    soft3d_pipeline p={vs,fs,&offset,&tex0};
    assert(soft3d_clear(&t,0)&&!soft3d_draw(&t,&p,v,3,bad,3));
    assert(soft3d_draw(&t,&p,v,3,idx,3)&&rgb[10*64+10]==0xffaa55&&z[10*64+10]==20&&rgb[1]==0);
    for(unsigned i=0;i<3;i++){v[i].rgb=0x00ff00;v[i].z=30;}
    assert(soft3d_draw(&t,&p,v,3,reverse,3)&&rgb[10*64+10]==0xffaa55);
    for(unsigned i=0;i<3;i++)v[i].z=10;
    assert(soft3d_draw(&t,&p,v,3,reverse,3)&&rgb[10*64+10]==0x00aa00&&z[10*64+10]==10);
    v[0].x=-8193;offset=0;assert(!soft3d_draw(&t,&p,v,3,idx,3));
    t.capacity=1;assert(!soft3d_clear(&t,0));return 0;
}
