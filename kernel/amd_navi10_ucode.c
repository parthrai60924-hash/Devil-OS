#include "amd_navi10_ucode.h"
/* GFX10.1 register dword indices including Navi10 GC segment bases.
 * References: AMD gc_10_1_0_offset.h, gc_10_1_0_sh_mask.h,
 * navi10_ip_offset.h and Linux gfx_v10_0.c direct CP loading path.
 * No PSP or MEC/RLC initialization is attempted here. */
enum { CP_CONTROL=0x21b6, CP_STATUS=0x21a0, HALT=0x15000000,
       IC_BASE=0xf840, JT_ADDR=0xf814, REG_END=0xf84b };
typedef struct {uint32_t off,len,ver,jt,n;} view;
static uint32_t le(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static int parse(const amd_navi10_ucode_image *im,view *v){
    const uint8_t *p=im->blob;
    if(!p||!im->pinned_cpu||im->blob_bytes<44||im->blob_bytes>16u*1024u*1024u)return 0;
    uint32_t hdr=le(p+4),off=le(p+24),len=le(p+20),jt=le(p+36),n=le(p+40);
    if(le(p)!=im->blob_bytes||le(p+8)!=1||le(p+12)!=0x0001000au||
       hdr<44||hdr>off||off>im->blob_bytes||(off&3)||!len||(len&3)||
       len>im->blob_bytes-off||len>im->pinned_bytes||jt>len/4||n>len/4-jt||
       !im->gpu_va||(im->gpu_va&4095)||im->gpu_va>=(1ull<<48)||
       im->pinned_bytes>(1ull<<48)-im->gpu_va)return 0;
    v->off=off;v->len=len;v->ver=le(p+16);v->jt=jt;v->n=n;return 1;
}
static uint32_t rd(const amd_navi10_ucode_io *io,uint32_t r){
    return io->read?io->read(io->ctx,r):io->bar5[r];
}
static void wr(const amd_navi10_ucode_io *io,uint32_t r,uint32_t v){
    if(io->write)io->write(io->ctx,r,v);else io->bar5[r]=v;
}
static int wait_bits(const amd_navi10_ucode_io *io,uint32_t reg,uint32_t mask,uint32_t want){
    for(unsigned i=0;i<50000;i++){
        uint32_t v=rd(io,reg);
        if(v==UINT32_MAX)return 0;
        if((v&mask)==want)return 1;
        io->delay_us(io->ctx,1);
    }
    return 0;
}
int amd_navi10_load_ucode(const amd_navi10_ucode_io *io,const amd_navi10_ucode_image im[AMD_UCODE_COUNT]){
    if(!io||!im||!io->authorize||!io->verify||!io->sync||!io->delay_us||
       (!!io->read!=!!io->write)||(!io->read&&(!io->bar5||io->bar_bytes<(REG_END+1u)*4u)))return 0;
    view v[AMD_UCODE_COUNT];
    if(!io->authorize(io->ctx))return 0;
    for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
        if(!parse(&im[i],&v[i])||!io->verify(io->ctx,i,im[i].blob,im[i].blob_bytes))return 0;
        for(unsigned j=0;j<i;j++)
            if(im[i].gpu_va<im[j].gpu_va+im[j].pinned_bytes&&
               im[j].gpu_va<im[i].gpu_va+im[i].pinned_bytes)return 0;
    }
    for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
        for(uint32_t b=0;b<v[i].len;b++)im[i].pinned_cpu[b]=im[i].blob[v[i].off+b];
        if(!io->sync(io->ctx,i,&im[i]))return 0;
    }
    uint32_t ctrl=rd(io,CP_CONTROL);
    if(ctrl==UINT32_MAX)return -1;
    wr(io,CP_CONTROL,ctrl|HALT);
    if(!wait_bits(io,CP_CONTROL,HALT,HALT)||!wait_bits(io,CP_STATUS,UINT32_MAX,0))return -1;
    for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
        uint32_t base=IC_BASE+4*i,addr=JT_ADDR+2*i;
        uint32_t op=rd(io,base+3);
        if(op==UINT32_MAX)return -1;
        wr(io,base+3,op|1u);
        if(!wait_bits(io,base+3,2,2))return -1;
        uint32_t cfg=rd(io,base+2);
        if(cfg==UINT32_MAX)return -1;
        wr(io,base+2,(cfg&~0x0380000fu)|0x10u);
        wr(io,base,(uint32_t)im[i].gpu_va);
        wr(io,base+1,(uint32_t)(im[i].gpu_va>>32));
        wr(io,addr,0);
        for(uint32_t j=0;j<v[i].n;j++)wr(io,addr+1,le(im[i].blob+v[i].off+4*(v[i].jt+j)));
        wr(io,addr,v[i].ver);
        if(rd(io,base)!=(uint32_t)im[i].gpu_va||
           (rd(io,base+1)&0xffffu)!=(uint32_t)(im[i].gpu_va>>32))return -1;
    }
    return 1;
}
