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

int devil_gl_vertices(const soft3d_vertex *v,size_t n){
    if(!current)return 0;
    if(n>65536 || (!v && n)){error(GL_INVALID_VALUE);return 0;}
    current->vertices=v;current->vertex_count=n;return 1;
}
static int draw_mode(unsigned mode){
    if(mode<=GL_TRIANGLE_FAN)return 1;
    error(GL_INVALID_ENUM);return 0;
}
static unsigned index_at(const unsigned char *p,unsigned first,unsigned i){
    if(!p)return first+i;
    uint16_t v=0;
    unsigned char *q=(unsigned char *)&v;
    q[0]=p[(size_t)i*2];q[1]=p[(size_t)i*2+1];return v;
}
/* Legacy fragment subset. Fold constant vec4 output into an RGB8 value.
 * Source is NUL terminated. Parse the entire program before publishing. */
static int ident(char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';
}
static const char *space(const char *s){
    while(*s==' '||*s=='\t'||*s=='\r'||*s=='\n')s++;
    return s;
}
static int token(const char **src,const char *word){
    const char *s=space(*src);
    int keyword=ident(*word);
    while(*word)if(*word++!=*s++)return 0;
    if(keyword&&ident(*s))return 0;
    *src=s;
    return 1;
}
static int component(const char **src,unsigned *out){
    const char *s=space(*src);
    unsigned whole=0,digits=0,fraction=0,scale=1;
    while(*s>='0'&&*s<='9'){
        if(++digits>6)return 0;
        whole=10*whole+(unsigned)(*s++-'0');
    }
    if(*s!='.')return 0;
    s++;
    while(*s>='0'&&*s<='9'){
        if(scale==1000000)return 0;
        fraction=10*fraction+(unsigned)(*s++-'0');
        scale*=10;
    }
    if(!digits&&scale==1)return 0;
    *out=whole?255:(fraction*255+scale/2)/scale;
    *src=s;
    return 1;
}
int devil_gl_compile_fragment(const char *s,devil_gl_fragment *out){
    if(!s||!out||!token(&s,"void")||!token(&s,"main")||!token(&s,"("))return 0;
    (void)token(&s,"void");
    if(!token(&s,")")||!token(&s,"{")||!token(&s,"gl_FragColor")||!token(&s,"="))return 0;
    devil_gl_fragment result={0};
    if(!token(&s,"gl_Color")){
        unsigned v[4];
        if(!token(&s,"vec4")||!token(&s,"(")||!component(&s,v))return 0;
        if(token(&s,")"))v[2]=v[1]=v[0];
        else{
            for(unsigned i=1;i<4;i++)if(!token(&s,",")||!component(&s,v+i))return 0;
            if(!token(&s,")"))return 0;
        }
        result.constant=1;
        result.rgb=(v[0]<<16)|(v[1]<<8)|v[2];
    }
    if(!token(&s,";")||!token(&s,"}")||*space(s))return 0;
    *out=result;
    return 1;
}
void devil_gl_use_fragment(const devil_gl_fragment *f){
    if(current)current->fragment=f?*f:(devil_gl_fragment){0};
}
static uint32_t shade(void *ctx,uint32_t rgb,uint32_t tex){
    (void)tex;
    devil_gl_fragment f=((devil_gl_context *)ctx)->fragment;
    return f.constant?f.rgb:rgb;
}
static void plot(soft3d_target *t,int x,int y,unsigned z,uint32_t rgb){
    if(x<0||y<0||(unsigned)x>=t->width||(unsigned)y>=t->height)return;
    size_t k=(size_t)y*t->width+(unsigned)x;
    if(z<t->depth[k]){t->depth[k]=z;t->color[k]=shade(current,rgb,0)&0xffffffu;}
}
static int abs_i(int x){return x<0?-x:x;}
static void line(soft3d_target *t,const soft3d_vertex *a,const soft3d_vertex *b){
    int dx=abs_i(b->x-a->x),dy=abs_i(b->y-a->y);
    int steps=dx>dy?dx:dy;
    if(!steps){plot(t,a->x,a->y,(unsigned)a->z,a->rgb);return;}
    for(int i=0;i<=steps;i++){
        int x=a->x+(b->x-a->x)*i/steps;
        int y=a->y+(b->y-a->y)*i/steps;
        unsigned z=(unsigned)(((int64_t)a->z*(steps-i)+(int64_t)b->z*i)/steps);
        uint32_t rgb=0;
        for(unsigned shift=0;shift<24;shift+=8){
            unsigned c=(((a->rgb>>shift)&255u)*(unsigned)(steps-i)+((b->rgb>>shift)&255u)*(unsigned)i)/(unsigned)steps;
            rgb|=c<<shift;
        }
        plot(t,x,y,z,rgb);
    }
}
static void draw(unsigned mode,unsigned first,unsigned n,const unsigned char *p){
    if(n<(mode==GL_POINTS?1u:mode<GL_TRIANGLES?2u:3u))return;
    if(!current->vertices){error(GL_INVALID_OPERATION);return;}
    for(unsigned i=0;i<n;i++){
        unsigned k=index_at(p,first,i);
        if(k>=current->vertex_count){error(GL_INVALID_OPERATION);return;}
        const soft3d_vertex *v=current->vertices+k;
        if(v->x< -8192||v->x>8192||v->y< -8192||v->y>8192||v->z<0||v->z>65535||v->u<0||v->u>65535||v->v<0||v->v>65535){error(GL_INVALID_OPERATION);return;}
    }
    if(mode<GL_TRIANGLES){
        soft3d_target *t=current->target;
        if(!t||!t->color||!t->depth||t->color==t->depth||!t->width||!t->height||t->width>2048||t->height>2048||t->width>t->capacity/t->height){error(GL_INVALID_OPERATION);return;}
        if(mode==GL_POINTS){
            for(unsigned i=0;i<n;i++){
                const soft3d_vertex *v=current->vertices+index_at(p,first,i);
                plot(t,v->x,v->y,(unsigned)v->z,v->rgb);
            }
        }else{
            for(unsigned i=0;i+1<n;i+=mode==GL_LINES?2u:1u)
                line(t,current->vertices+index_at(p,first,i),current->vertices+index_at(p,first,i+1));
            if(mode==GL_LINE_LOOP)line(t,current->vertices+index_at(p,first,n-1),current->vertices+index_at(p,first,0));
        }
        return;
    }
    soft3d_pipeline pipeline={.fragment=shade,.uniforms=current};
    for(unsigned i=0;i+2<n;i+=mode==GL_TRIANGLES?3:1){
        unsigned a=mode==GL_TRIANGLE_FAN?0:i,b=i+1,c=i+2;
        if(mode==GL_TRIANGLE_STRIP&&(i&1)){unsigned t=a;a=b;b=t;}
        uint16_t tri[3]={(uint16_t)index_at(p,first,a),(uint16_t)index_at(p,first,b),(uint16_t)index_at(p,first,c)};
        if(!soft3d_draw(current->target,&pipeline,current->vertices,current->vertex_count,tri,3)){error(GL_INVALID_OPERATION);return;}
    }
}
void glDrawArrays(unsigned mode,int first,int count){
    if(!current||!draw_mode(mode))return;
    if(first<0||count<0||(unsigned)first>current->vertex_count||(unsigned)count>current->vertex_count-(unsigned)first){error(GL_INVALID_VALUE);return;}
    draw(mode,(unsigned)first,(unsigned)count,0);
}
void glDrawElements(unsigned mode,int count,unsigned type,const void *indices){
    if(!current||!draw_mode(mode))return;
    if(type!=GL_UNSIGNED_SHORT){error(GL_INVALID_ENUM);return;}
    if(count<0||count>196608||(!indices&&count)){error(GL_INVALID_VALUE);return;}
    draw(mode,0,(unsigned)count,indices);
}
