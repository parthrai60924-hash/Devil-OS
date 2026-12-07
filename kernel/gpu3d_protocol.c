#include "gpu3d.h"
#include "gpu3d_protocol.h"
/* VirtIO 1.2 GPU control header: six LE32 words on x86-64.
 * FENCE ensures a successful reply acknowledges completed work. */
static gpu3d_exchange transfer;
static uint64_t fence;
static uint32_t request[GPU3D_MAX_WORDS+8];
void gpu3d_protocol_bind(gpu3d_exchange exchange){transfer=exchange;fence=0;}
static int begin(uint32_t type,uint32_t ctx){
    if(!transfer || fence==UINT64_MAX)return 0;
    ++fence;
    for(unsigned i=0;i<8;i++)request[i]=0;
    request[0]=type;request[1]=1;
    request[2]=(uint32_t)fence;request[3]=(uint32_t)(fence>>32);
    request[4]=ctx;return 1;
}
static int end(unsigned words){return transfer(request,words*4);}
int gpu3d_context_create(uint32_t ctx){
    if(!ctx||!begin(0x200,ctx))return 0;
    request[6]=5;
    for(unsigned i=8;i<24;i++)request[i]=0;
    request[8]=0x69766564;request[9]=0x6c; /* devil */
    return end(24);
}
int gpu3d_context_destroy(uint32_t ctx){return ctx&&begin(0x201,ctx)&&end(6);}
int gpu3d_resource_create(uint32_t id,uint32_t target,uint32_t format,uint32_t bind,
    uint32_t width,uint32_t height,uint32_t depth,uint32_t array){
    if(!id||!width||!height||!depth||!array||!begin(0x204,0))return 0;
    request[6]=id;request[7]=target;request[8]=format;request[9]=bind;
    request[10]=width;request[11]=height;request[12]=depth;request[13]=array;
    request[14]=0;request[15]=0;request[16]=0;request[17]=0;
    return end(18);
}
static int ctx_res(uint32_t type,uint32_t ctx,uint32_t id){
    if(!ctx||!id||!begin(type,ctx))return 0;
    request[6]=id;return end(8);
}
int gpu3d_resource_attach(uint32_t ctx,uint32_t id){return ctx_res(0x202,ctx,id);}
int gpu3d_resource_detach(uint32_t ctx,uint32_t id){return ctx_res(0x203,ctx,id);}
int gpu3d_resource_unref(uint32_t id){
    if(!id||!begin(0x102,0))return 0;
    request[6]=id;return end(8);
}
int gpu3d_submit(uint32_t ctx,const uint32_t *words,unsigned count){
    if(!ctx||!words||!count||count>GPU3D_MAX_WORDS||!begin(0x207,ctx))return 0;
    request[6]=count*4;
    for(unsigned i=0;i<count;i++)request[8+i]=words[i];
    return end(8+count);
}

int gpu3d_backing_attach(uint32_t id,uint64_t phys,uint32_t bytes){
    if(!id||!phys||(phys&4095)||!bytes||bytes>4096||phys>UINT64_MAX-bytes||!begin(0x106,0))return 0;
    request[6]=id;request[7]=1;request[8]=(uint32_t)phys;request[9]=(uint32_t)(phys>>32);request[10]=bytes;request[11]=0;
    return end(12);
}
int gpu3d_backing_detach(uint32_t id){
    if(!id||!begin(0x107,0))return 0;
    request[6]=id;return end(8);
}
int gpu3d_readback(uint32_t ctx,uint32_t id,uint32_t w,uint32_t h){
    if(!ctx||!id||!w||!h||w>1024||h>1024||w*h>1024||!begin(0x206,ctx))return 0;
    for(unsigned i=6;i<18;i++)request[i]=0;
    request[9]=w;request[10]=h;request[11]=1;request[14]=id;request[16]=w*4;request[17]=w*h*4;
    return end(18);
}
/* VirGL surface, framebuffer, clear; no shader or draw call. The caller
 * supplies an attached B8G8R8A8_UNORM render target and unique surface ID.
 * Color bits R,G,B,A map to exact binary32 0.0 or 1.0. */
int gpu3d_clear_rgba8(uint32_t ctx,uint32_t id,uint32_t surface,unsigned color){
    if(!ctx||!id||!surface||color>15)return 0;
    uint32_t words[19];
    words[0]=(5u<<16)|(8u<<8)|1u;words[1]=surface;words[2]=id;words[3]=1;words[4]=0;words[5]=0;
    words[6]=(3u<<16)|5u;words[7]=1;words[8]=0;words[9]=surface;
    words[10]=(8u<<16)|7u;words[11]=4;
    for(unsigned i=0;i<4;i++)words[12+i]=(color&(1u<<i))?0x3f800000u:0;
    words[16]=0;words[17]=0;words[18]=0;
    return gpu3d_submit(ctx,words,19);
}

/* Buffer resources use byte-addressed PIPE_BUFFER/R8_UNORM storage.
 * Caller owns IDs, backing lifetime, context attachment and serialization. */
int gpu3d_buffer_create(uint32_t id,uint32_t bytes,int index){
    if(!bytes)return 0;
    return gpu3d_resource_create(id,0,64,index?32:16,bytes,1,1,1);
}
int gpu3d_buffer_upload(uint32_t ctx,uint32_t id,uint32_t capacity,uint32_t offset,uint32_t bytes){
    if(!ctx||!id||!capacity||capacity>4096||!bytes||offset>capacity||bytes>capacity-offset||!begin(0x205,ctx))return 0;
    request[6]=offset;request[7]=0;request[8]=0;
    request[9]=bytes;request[10]=1;request[11]=1;
    request[12]=offset;request[13]=0;request[14]=id;request[15]=0;
    request[16]=0;request[17]=0;
    return end(18);
}
int gpu3d_vertex_bind(uint32_t ctx,uint32_t id,uint32_t stride,uint32_t offset){
    if(!id||!stride)return 0;
    uint32_t words[4]={0x30006,stride,offset,id};
    return gpu3d_submit(ctx,words,4);
}
int gpu3d_index_bind(uint32_t ctx,uint32_t id,uint32_t size,uint32_t offset){
    if(!id){uint32_t words[2]={0x1000b,0};return gpu3d_submit(ctx,words,2);}
    if((size!=1&&size!=2&&size!=4)||offset%size)return 0;
    uint32_t words[4]={0x3000b,id,size,offset};
    return gpu3d_submit(ctx,words,4);
}

/* Legacy VirGL TGSI text shaders; serialized caller, host compiles at draw.
 * Bounded single-packet upload, no stream output or compute shader. */
int gpu3d_shader_create(uint32_t ctx,uint32_t id,uint32_t stage,const char *text,unsigned bytes,unsigned tokens){
    if(!ctx||!id||stage>1||!text||bytes<2||bytes>(GPU3D_MAX_WORDS-6)*4u||!tokens||tokens>4096)return 0;
    if(text[bytes-1])return 0;
    for(unsigned i=0;i<bytes-1;i++)if(!text[i])return 0;
    unsigned n=(bytes+3)/4;
    static uint32_t words[GPU3D_MAX_WORDS];
    words[0]=((5+n)<<16)|0x401;
    words[1]=id;words[2]=stage;words[3]=bytes;words[4]=tokens;words[5]=0;
    for(unsigned i=0;i<n;i++)words[6+i]=0;
    for(unsigned i=0;i<bytes;i++)words[6+i/4]|=(uint32_t)(uint8_t)text[i]<<((i%4)*8);
    return gpu3d_submit(ctx,words,6+n);
}
int gpu3d_shader_bind(uint32_t ctx,uint32_t id,uint32_t stage){
    if(stage>1)return 0;
    uint32_t words[3]={0x2001f,id,stage};
    return gpu3d_submit(ctx,words,3);
}
int gpu3d_shader_destroy(uint32_t ctx,uint32_t id){
    if(!id)return 0;
    uint32_t words[2]={0x10403,id};
    return gpu3d_submit(ctx,words,2);
}
int gpu3d_shader_constants(uint32_t ctx,uint32_t stage,uint32_t slot,const uint32_t *data,unsigned count){
    if(stage>1||slot!=0||!data||!count||count%4||count>GPU3D_MAX_WORDS-3)return 0;
    static uint32_t words[GPU3D_MAX_WORDS];
    words[0]=((count+2)<<16)|12u;words[1]=stage;words[2]=slot;
    for(unsigned i=0;i<count;i++)words[3+i]=data[i];
    return gpu3d_submit(ctx,words,count+3);
}

/* Minimal fixed-state triangle pipeline for a 16x16 render target.
 * State object IDs must be unused in this context. Positions are float4. */
int gpu3d_triangle_state(uint32_t ctx,uint32_t base,uint32_t vertex){
    if(!base||base>UINT32_MAX-3||!vertex)return 0;
    uint32_t blend[12]={0xb0101,base,0,0,0x78000000};
    uint32_t raster[10]={0x90201,base+1,0x60000002,0x3f800000,0,0,0x3f800000,0,0,0};
    uint32_t dsa[6]={0x50301,base+2,0,0,0,0};
    uint32_t ve[6]={0x50501,base+3,0,0,0,31};
    uint32_t bind[]={0x10102,base,0x10202,base+1,0x10302,base+2,0x10502,base+3};
    uint32_t viewport[]={0x70004,0,0x41000000,0x41000000,0x3f000000,0x41000000,0x41000000,0x3f000000};
    return gpu3d_submit(ctx,blend,12)&&gpu3d_submit(ctx,raster,10)&&gpu3d_submit(ctx,dsa,6)&&gpu3d_submit(ctx,ve,6)&&gpu3d_submit(ctx,bind,8)&&gpu3d_submit(ctx,viewport,8)&&gpu3d_vertex_bind(ctx,vertex,16,0)&&gpu3d_index_bind(ctx,0,0,0);
}
int gpu3d_draw_triangle(uint32_t ctx){
    uint32_t words[13]={0xc0008,0,3,4,0,1,0,0,0,0,0,2,0};
    return gpu3d_submit(ctx,words,13);
}

/* Single-level BGRA8 sampler texture, backed by one caller-owned DMA page.
 * Caller must attach the resource and populate backing before upload.
 * The caller retains backing until fenced transfer and cleanup complete. */
static int texture_size(uint32_t w,uint32_t h,uint32_t *bytes){
    if(!w||!h||w>1024||h>1024||w>1024/h)return 0;
    *bytes=w*h*4u;return 1;
}
int gpu3d_texture_create(uint32_t id,uint32_t w,uint32_t h){
    uint32_t bytes;
    if(!id||!texture_size(w,h,&bytes))return 0;
    return gpu3d_resource_create(id,2,1,8,w,h,1,1);
}
int gpu3d_texture_upload(uint32_t ctx,uint32_t id,uint32_t w,uint32_t h,uint32_t capacity){
    uint32_t bytes;
    if(!ctx||!id||!texture_size(w,h,&bytes)||capacity<bytes||capacity>4096||!begin(0x205,ctx))return 0;
    for(unsigned i=6;i<18;i++)request[i]=0;
    request[9]=w;request[10]=h;request[11]=1;
    request[14]=id;request[16]=w*4u;request[17]=bytes;
    return end(18);
}

/* Legacy VirGL sampler objects for a level-zero BGRA8 2D texture.
 * Caller owns unique handles, resource attachment and serialized submission. */
int gpu3d_sampler_view_create(uint32_t ctx,uint32_t view,uint32_t texture){
    if(!ctx||!view||!texture)return 0;
    const uint32_t words[]={0x60601,view,texture,1,0,0,
                           (0u)|(1u<<3)|(2u<<6)|(3u<<9)};
    return gpu3d_submit(ctx,words,7);
}
int gpu3d_sampler_create(uint32_t ctx,uint32_t sampler,int linear){
    if(!ctx||!sampler||(linear!=0&&linear!=1))return 0;
    /* Clamp-to-edge (2), nearest or linear, no mip filtering (2). */
    uint32_t state=2u|(2u<<3)|(2u<<6)|((uint32_t)linear<<9)|
                   (2u<<11)|((uint32_t)linear<<13);
    const uint32_t words[]={0x90701,sampler,state,0,0,0,0,0,0,0};
    return gpu3d_submit(ctx,words,10);
}
int gpu3d_sampler_bind(uint32_t ctx,uint32_t view,uint32_t sampler){
    if(!ctx||(!view!=!sampler))return 0;
    /* Fragment stage, slot zero; zero handles unbind both objects. */
    const uint32_t words[]={0x3000a,1,0,view,0x30012,1,0,sampler};
    return gpu3d_submit(ctx,words,8);
}
int gpu3d_sampler_destroy(uint32_t ctx,uint32_t view,uint32_t sampler){
    if(!ctx||!view||!sampler||view==sampler)return 0;
    const uint32_t words[]={0x10603,view,0x10703,sampler};
    return gpu3d_submit(ctx,words,4);
}

/* General legacy VirGL draw helpers. Caller owns bound state, resource
 * bounds and synchronization. Viewport values are IEEE-754 binary32 words. */
int gpu3d_viewport_set(uint32_t ctx,const uint32_t scale[3],const uint32_t translate[3]){
    if(!ctx||!scale||!translate)return 0;
    uint32_t words[]={0x70004,0,scale[0],scale[1],scale[2],
        translate[0],translate[1],translate[2]};
    return gpu3d_submit(ctx,words,8);
}
int gpu3d_draw_arrays(uint32_t ctx,uint32_t mode,uint32_t first,uint32_t count){
    if(!ctx||mode>6||!count||first>UINT32_MAX-(count-1))return 0;
    uint32_t words[13]={0xc0008,first,count,mode,0,1,0,0,0,0,0,UINT32_MAX,0};
    return gpu3d_submit(ctx,words,13);
}

/* Indexed legacy draw. The caller supplies the actual index buffer capacity,
 * ensures indices reference valid vertices, and owns resource lifetime.
 * Leave index buffer bound after submission, matching index_bind semantics. */
int gpu3d_draw_indexed(uint32_t ctx,uint32_t id,uint32_t size,uint32_t offset,
    uint32_t capacity,uint32_t mode,uint32_t first,uint32_t count){
    if(!ctx||!id||(size!=1&&size!=2&&size!=4)||offset%size||
       offset>=capacity||mode>6||!count)return 0;
    uint32_t available=(capacity-offset)/size;
    if(first>=available||count>available-first)return 0;
    if(!gpu3d_index_bind(ctx,id,size,offset))return 0;
    /* DRAW_VBO: indexed=1, one instance, no bias/restart, unknown bounds. */
    uint32_t words[13]={0xc0008,first,count,mode,1,1,0,0,0,0,0,UINT32_MAX,0};
    return gpu3d_submit(ctx,words,13);
}

/* Legacy VirGL wire-encoded pipeline objects. Caller checks host caps,
 * owns handles and validates payload fields and resource lifetimes. */
static int pipeline_type(unsigned type){
    return type==1||type==2||type==3||type==5;
}
int gpu3d_state_create(uint32_t ctx,unsigned type,uint32_t handle,
                       const uint32_t *payload,unsigned count){
    if(!ctx||!handle||!payload||!pipeline_type(type))return 0;
    if((type==1&&count!=10)||(type==2&&count!=8)||
       (type==3&&count!=4)||(type==5&&(!count||count%4||count>128)))return 0;
    uint32_t words[130];
    words[0]=((count+1u)<<16)|(type<<8)|1u;
    words[1]=handle;
    for(unsigned i=0;i<count;i++)words[i+2]=payload[i];
    return gpu3d_submit(ctx,words,count+2);
}
int gpu3d_state_bind(uint32_t ctx,unsigned type,uint32_t handle){
    if(!ctx||!pipeline_type(type))return 0;
    uint32_t words[]={0x10000u|(type<<8)|2u,handle};
    return gpu3d_submit(ctx,words,2);
}
int gpu3d_state_destroy(uint32_t ctx,unsigned type,uint32_t handle){
    if(!ctx||!handle||!pipeline_type(type))return 0;
    uint32_t words[]={0x10000u|(type<<8)|3u,handle};
    return gpu3d_submit(ctx,words,2);
}
int gpu3d_surface_create(uint32_t ctx,uint32_t handle,uint32_t resource,
                         uint32_t format,uint32_t level,uint32_t layers){
    if(!ctx||!handle||!resource||!format)return 0;
    uint32_t words[]={0x50801,handle,resource,format,level,layers};
    return gpu3d_submit(ctx,words,6);
}
int gpu3d_surface_destroy(uint32_t ctx,uint32_t handle){
    if(!ctx||!handle)return 0;
    uint32_t words[]={0x10803,handle};
    return gpu3d_submit(ctx,words,2);
}
int gpu3d_framebuffer_bind(uint32_t ctx,uint32_t depth,
                           const uint32_t *colors,unsigned count){
    if(!ctx||count>8||(count&&!colors))return 0;
    uint32_t words[11];
    words[0]=((count+2u)<<16)|5u;words[1]=count;words[2]=depth;
    for(unsigned i=0;i<count;i++)words[i+3]=colors[i];
    return gpu3d_submit(ctx,words,count+3);
}
int gpu3d_vertex_buffers_bind(uint32_t ctx,const uint32_t *triples,unsigned count){
    if(!ctx||!triples||!count||count>32)return 0;
    uint32_t words[97];words[0]=((count*3u)<<16)|6u;
    for(unsigned i=0;i<count*3u;i++)words[i+1]=triples[i];
    return gpu3d_submit(ctx,words,count*3u+1);
}
