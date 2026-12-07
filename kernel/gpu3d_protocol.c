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
