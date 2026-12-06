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
