#include "soft3d.h"
#include "spirv.inc"
#include "spirv_demo.inc"
#define LIMIT 2048
#define COORD 8192
static int valid(const soft3d_target *t){
    return t&&t->color&&t->depth&&t->color!=t->depth&&t->width&&t->height&&
        t->width<=LIMIT&&t->height<=LIMIT&&t->capacity>=(size_t)t->width*t->height;
}
int soft3d_clear(soft3d_target *t,uint32_t rgb){
    if(!valid(t))return 0;
    for(size_t i=0;i<(size_t)t->width*t->height;i++){t->color[i]=rgb&0xffffff;t->depth[i]=UINT32_MAX;}
    return 1;
}
static int texvalid(const soft3d_texture *t){return !t||(t->pixels&&t->width&&t->height&&t->width<=LIMIT&&t->height<=LIMIT&&t->capacity>=(size_t)t->width*t->height);}
static int vertexvalid(const soft3d_vertex *v){
    return v->x>=-COORD&&v->x<=COORD&&v->y>=-COORD&&v->y<=COORD&&v->z>=0&&v->z<=65535&&v->u>=0&&v->u<=65535&&v->v>=0&&v->v<=65535;
}
/* Evaluate doubled pixel centers. Positive edge corresponds to clockwise
 * order in screen coordinates. Top-left fill rule prevents shared-edge overlap. */
static int64_t edge(const soft3d_vertex *a,const soft3d_vertex *b,int x,int y){
    return (int64_t)(b->x-a->x)*(y-2*a->y)-(int64_t)(b->y-a->y)*(x-2*a->x);
}
static int incl(const soft3d_vertex *a,const soft3d_vertex *b){return b->y<a->y||(b->y==a->y&&b->x>a->x);}
static int min(int a,int b){return a<b?a:b;}
static int max(int a,int b){return a>b?a:b;}
static unsigned interpolate(int64_t w0,int64_t w1,int64_t w2,unsigned a,unsigned b,unsigned c,int64_t area){
    return (unsigned)((w0*a+w1*b+w2*c)/area);
}
uint32_t soft3d_modulate(void *unused,uint32_t a,uint32_t b){
    (void)unused;uint32_t out=0;for(unsigned i=0;i<24;i+=8)out|=((((a>>i)&255)*((b>>i)&255)+127)/255)<<i;return out;
}
static void triangle(soft3d_target *t,const soft3d_pipeline *p,soft3d_vertex *v){
    const soft3d_vertex *a=v,*b=v+1,*c=v+2;
    int64_t area=edge(a,b,2*c->x,2*c->y);if(!area)return;
    if(area<0){const soft3d_vertex *tmp=b;b=c;c=tmp;area=-area;}
    int x0=max(0,min(a->x,min(b->x,c->x))),x1=min((int)t->width-1,max(a->x,max(b->x,c->x)));
    int y0=max(0,min(a->y,min(b->y,c->y))),y1=min((int)t->height-1,max(a->y,max(b->y,c->y)));
    for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
        int64_t w0=edge(b,c,2*x+1,2*y+1),w1=edge(c,a,2*x+1,2*y+1),w2=edge(a,b,2*x+1,2*y+1);
        if(w0<0||w1<0||w2<0||(!w0&&!incl(b,c))||(!w1&&!incl(c,a))||(!w2&&!incl(a,b)))continue;
        size_t i=(size_t)y*t->width+x;
        unsigned z=interpolate(w0,w1,w2,a->z,b->z,c->z,area);if(z>=t->depth[i])continue;
        uint32_t rgb=0,tex=0xffffff;
        for(unsigned k=0;k<24;k+=8)rgb|=interpolate(w0,w1,w2,(a->rgb>>k)&255,(b->rgb>>k)&255,(c->rgb>>k)&255,area)<<k;
        if(p&&p->texture){
            const soft3d_texture *s=p->texture;
            unsigned u=interpolate(w0,w1,w2,a->u,b->u,c->u,area),vv=interpolate(w0,w1,w2,a->v,b->v,c->v,area);
            unsigned tx=u*(s->width-1)/65535,ty=vv*(s->height-1)/65535;
            tex=s->pixels[(size_t)ty*s->width+tx];
        }
        t->color[i]=(p&&p->fragment?p->fragment(p->uniforms,rgb,tex):soft3d_modulate(0,rgb,tex))&0xffffff;
        t->depth[i]=z;
    }
}
int soft3d_draw(soft3d_target *t,const soft3d_pipeline *p,const soft3d_vertex *vertices,size_t nv,const uint16_t *indices,size_t ni){
    if(!valid(t)||!vertices||!nv||nv>65536||!indices||!ni||ni%3||ni>196608||!texvalid(p?p->texture:0))return 0;
    for(size_t i=0;i<ni;i++)if(indices[i]>=nv)return 0;
    for(size_t i=0;i<ni;i+=3){
        soft3d_vertex v[3];
        for(unsigned j=0;j<3;j++){
            const soft3d_vertex *in=vertices+indices[i+j];v[j]=*in;
            if(p&&p->vertex&&!p->vertex(p->uniforms,in,v+j))return 0;
            if(!vertexvalid(v+j))return 0;
        }
        triangle(t,p,v);
    }
    return 1;
}
int soft3d_demo(uint32_t *rgb,uint32_t *depth,size_t cap){
    soft3d_target t={rgb,depth,64,64,cap};
    static const soft3d_vertex v[]={{4,4,1000,0,0,0xffffff},{60,8,1000,65535,0,0xffffff},{8,60,1000,0,65535,0xffffff},
        {16,16,100,0,0,0xff0000},{48,16,100,0,0,0x00ff00},{16,48,100,0,0,0x0000ff}};
    static const uint16_t idx[]={0,1,2,3,4,5};
    devil_spv_fragment shader;
    if(!devil_spv_import(sp_demo,sizeof(sp_demo)/sizeof(*sp_demo),&shader))return 0;
    soft3d_pipeline pipeline={.fragment=devil_spv_shade,.uniforms=&shader};
    /* Exercise the shader before rendering the original reference frame. */
    if(!soft3d_clear(&t,0)||!soft3d_draw(&t,&pipeline,v,6,idx+3,3))return 0;
    uint32_t pixel=rgb[20*64+20];
    if((pixel&255)<=((pixel>>16)&255))return 0;
    return soft3d_clear(&t,0x101820)&&soft3d_draw(&t,0,v,6,idx,6)&&depth[20*64+20]==100&&rgb[0]==0x101820;
}
