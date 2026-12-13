#include "amd_navi10_ring.h"
uint32_t amd_pm4_type3(unsigned opcode,unsigned total){
    /* total includes the header; COUNT field is body dwords minus one. */
    return 0xc0000000u|((uint32_t)((total-2u)&0x3fffu)<<16)|((uint32_t)(opcode&0xffu)<<8);
}
int amd_navi10_ring_init(amd_navi10_ring *r,volatile uint32_t *mem,uint32_t dwords,uint32_t align,
    void *ctx,int (*rp)(void *,uint32_t *),int (*cw)(void *,uint32_t)){
    if(!r||!mem||!rp||!cw||dwords<64||dwords>(1u<<20)||(dwords&(dwords-1)))return 0;
    if(!align||(align&(align-1))||align>dwords/4)return 0;
    r->mem=mem;r->dwords=dwords;r->wptr=0;r->committed=0;r->align=align;
    r->ctx=ctx;r->read_rptr=rp;r->commit_wptr=cw;
    return 1;
}
uint32_t amd_navi10_ring_space(const amd_navi10_ring *r){
    uint32_t rptr;
    if(!r||!r->read_rptr||r->read_rptr(r->ctx,&rptr)!=1||rptr>=r->dwords)return 0;
    /* One dword stays free so a full ring is distinguishable from empty. */
    return (rptr-r->wptr-1u)&(r->dwords-1u);
}
int amd_navi10_ring_emit(amd_navi10_ring *r,const uint32_t *w,unsigned n){
    if(!r||!w||!n||n>r->dwords/2||amd_navi10_ring_space(r)<n)return 0;
    uint32_t mask=r->dwords-1u;
    for(unsigned i=0;i<n;i++)r->mem[(r->wptr+i)&mask]=w[i];
    r->wptr=(r->wptr+n)&mask;
    return 1;
}
int amd_navi10_ring_write_fence(amd_navi10_ring *r,uint64_t addr,uint32_t value){
    if(addr&3u)return 0;
    /* control: DST_SEL=5 (memory), WR_CONFIRM; body = control, addr lo/hi, data. */
    uint32_t w[5]={amd_pm4_type3(PM4_IT_WRITE_DATA,5),(5u<<8)|(1u<<20),
        (uint32_t)addr,(uint32_t)(addr>>32),value};
    return amd_navi10_ring_emit(r,w,5);
}
int amd_navi10_ring_indirect(amd_navi10_ring *r,uint64_t addr,uint32_t dwords,unsigned vmid){
    if((addr&3u)||!dwords||dwords>0xfffffu||vmid>15)return 0;
    uint32_t w[4]={amd_pm4_type3(PM4_IT_INDIRECT_BUFFER,4),(uint32_t)addr&~3u,
        (uint32_t)(addr>>32),dwords|((uint32_t)vmid<<24)};
    return amd_navi10_ring_emit(r,w,4);
}
int amd_navi10_ring_commit(amd_navi10_ring *r){
    if(!r||!r->commit_wptr)return 0;
    uint32_t pad=(r->align-(r->wptr&(r->align-1u)))&(r->align-1u);
    /* A NOP packet is at least two dwords; widen a one-dword gap by a block. */
    if(pad==1)pad+=r->align;
    if(pad){
        if(amd_navi10_ring_space(r)<pad)return 0;
        uint32_t mask=r->dwords-1u;
        r->mem[r->wptr&mask]=amd_pm4_type3(PM4_IT_NOP,pad);
        for(uint32_t i=1;i<pad;i++)r->mem[(r->wptr+i)&mask]=0;
        r->wptr=(r->wptr+pad)&mask;
    }
    __asm__ volatile("" ::: "memory");
    if(r->commit_wptr(r->ctx,r->wptr)!=1)return 0;
    r->committed=r->wptr;
    return 1;
}
