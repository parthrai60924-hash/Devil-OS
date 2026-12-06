#include "gfx_api.h"
static void copy_vertex(soft3d_vertex *d,const soft3d_vertex *s){
    d->x=s->x;d->y=s->y;d->z=s->z;d->u=s->u;d->v=s->v;d->rgb=s->rgb;
}
static int draw(soft3d_target *t,const soft3d_pipeline *p,const soft3d_vertex *v,unsigned n){
    if(!n||n>GFX_MAX_VERTICES||n%3)return 0;
    uint16_t indices[GFX_MAX_VERTICES];
    for(unsigned i=0;i<n;i++)indices[i]=(uint16_t)i;
    return soft3d_draw(t,p,v,n,indices,n);
}
int gfx_begin(gfx_immediate *g,soft3d_target *t,const soft3d_pipeline *p){
    if(!g||!t||g->recording)return 0;
    g->target=t;g->pipeline=p;g->count=0;g->recording=1;return 1;
}
int gfx_vertex(gfx_immediate *g,const soft3d_vertex *v){
    if(!g||!v||!g->recording||g->count>=GFX_MAX_VERTICES)return 0;
    copy_vertex(g->vertices+g->count++,v);return 1;
}
int gfx_end(gfx_immediate *g){
    if(!g||!g->recording)return 0;
    g->recording=0;return draw(g->target,g->pipeline,g->vertices,g->count);
}
int gfx_list_begin(gfx_list *g){
    if(!g||g->state==1)return 0;
    g->count=0;g->used=0;g->state=1;return 1;
}
int gfx_list_clear(gfx_list *g,uint32_t rgb){
    if(!g||g->state!=1||g->count>=GFX_MAX_COMMANDS)return 0;
    gfx_command *c=g->commands+g->count++;c->kind=1;c->color=rgb;return 1;
}
int gfx_list_triangles(gfx_list *g,const soft3d_pipeline *p,const soft3d_vertex *v,unsigned n){
    if(!g||g->state!=1||g->count>=GFX_MAX_COMMANDS||g->used>GFX_MAX_VERTICES||!v||!n||n%3||n>GFX_MAX_VERTICES-g->used)return 0;
    gfx_command *c=g->commands+g->count++;c->kind=2;c->first=g->used;c->count=n;c->pipeline=p;
    for(unsigned i=0;i<n;i++)copy_vertex(g->vertices+g->used+i,v+i);
    g->used+=n;return 1;
}
int gfx_list_end(gfx_list *g){
    if(!g||g->state!=1||!g->count)return 0;
    g->state=2;return 1;
}
int gfx_list_execute(const gfx_list *g,soft3d_target *t){
    if(!g||g->state!=2||!t||!g->count||g->count>GFX_MAX_COMMANDS||g->used>GFX_MAX_VERTICES)return 0;
    for(unsigned i=0;i<g->count;i++){
        const gfx_command *c=g->commands+i;
        if(c->kind==1){if(!soft3d_clear(t,c->color))return 0;}
        else if(c->kind==2){
            if(c->first>g->used||c->count>g->used-c->first||!draw(t,c->pipeline,g->vertices+c->first,c->count))return 0;
        }else return 0;
    }return 1;
}
