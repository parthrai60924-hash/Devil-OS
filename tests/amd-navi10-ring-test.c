#include <assert.h>
#include <string.h>
#include "amd_navi10_ring.h"
static uint32_t mem[64];
typedef struct {uint32_t rptr,committed;int fail_rptr,fail_commit,commits;} mock;
static int rp(void *c,uint32_t *r){mock *m=c;if(m->fail_rptr)return 0;*r=m->rptr;return 1;}
static int cw(void *c,uint32_t w){mock *m=c;if(m->fail_commit)return 0;m->committed=w;m->commits++;return 1;}
int main(void){
    mock m={0};amd_navi10_ring r;
    /* PM4 header encodings. */
    assert(amd_pm4_type3(PM4_IT_NOP,2)==0xc0001000u);
    assert(amd_pm4_type3(PM4_IT_WRITE_DATA,5)==0xc0033700u);
    assert(amd_pm4_type3(PM4_IT_INDIRECT_BUFFER,4)==0xc0023f00u);
    /* Init validation. */
    assert(!amd_navi10_ring_init(&r,mem,48,8,&m,rp,cw));      /* not power of two */
    assert(!amd_navi10_ring_init(&r,mem,32,8,&m,rp,cw));      /* too small */
    assert(!amd_navi10_ring_init(&r,mem,64,3,&m,rp,cw));      /* align not pow2 */
    assert(!amd_navi10_ring_init(&r,mem,64,32,&m,rp,cw));     /* align too large */
    assert(!amd_navi10_ring_init(&r,0,64,8,&m,rp,cw)&&!amd_navi10_ring_init(&r,mem,64,8,&m,0,cw));
    assert(amd_navi10_ring_init(&r,mem,64,8,&m,rp,cw));
    assert(amd_navi10_ring_space(&r)==63);
    /* Fence packet words. */
    assert(amd_navi10_ring_write_fence(&r,0x1234567800ull,0xcafe));
    assert(mem[0]==0xc0033700u&&mem[1]==((5u<<8)|(1u<<20))&&mem[2]==0x34567800u&&mem[3]==0x12&&mem[4]==0xcafe);
    assert(!amd_navi10_ring_write_fence(&r,0x1002,1));        /* unaligned */
    /* Indirect buffer words. */
    assert(amd_navi10_ring_indirect(&r,0x100000ull,16,3));
    assert(mem[5]==0xc0023f00u&&mem[6]==0x100000&&mem[7]==0&&mem[8]==(16u|(3u<<24)));
    assert(!amd_navi10_ring_indirect(&r,0x100001,16,0)&&!amd_navi10_ring_indirect(&r,0x1000,0,0)&&!amd_navi10_ring_indirect(&r,0x1000,4,16));
    /* Commit pads to 8-dword alignment with a NOP and publishes wptr. */
    assert(r.wptr==9);
    assert(amd_navi10_ring_commit(&r)&&m.committed==16&&r.wptr==16&&m.commits==1);
    assert(mem[9]==amd_pm4_type3(PM4_IT_NOP,7)&&mem[10]==0);
    /* Already aligned: no padding. */
    assert(amd_navi10_ring_commit(&r)&&m.committed==16);
    /* One-dword gap is widened so a valid NOP packet fits. */
    uint32_t one[1]={0},seven[7]={0};
    m.rptr=16;
    assert(amd_navi10_ring_emit(&r,seven,7)&&r.wptr==23);
    assert(amd_navi10_ring_commit(&r)&&r.wptr==32&&mem[23]==amd_pm4_type3(PM4_IT_NOP,9));
    /* Wrap-around: consumer catches up, ring wraps and data lands at the start. */
    m.rptr=32;uint32_t big[20];for(unsigned i=0;i<20;i++)big[i]=100+i;
    assert(amd_navi10_ring_emit(&r,big,20));
    m.rptr=52;assert(amd_navi10_ring_emit(&r,big,20)&&r.wptr==(52+20)%64+0*1&&r.wptr==8);
    assert(mem[63]==100+11&&mem[0]==100+12&&mem[7]==100+19);
    /* Full ring is refused without writing anything. */
    uint32_t before[64];memcpy(before,mem,sizeof mem);
    m.rptr=20; /* only 11 dwords free */
    uint32_t huge[30]={0};
    assert(!amd_navi10_ring_emit(&r,huge,30)&&!memcmp(before,mem,sizeof mem)&&r.wptr==8);
    /* Fail closed on rptr read failure, invalid rptr, and commit failure. */
    m.fail_rptr=1;assert(amd_navi10_ring_space(&r)==0&&!amd_navi10_ring_emit(&r,one,1));m.fail_rptr=0;
    m.rptr=64;assert(amd_navi10_ring_space(&r)==0);m.rptr=8;
    m.fail_commit=1;uint32_t c0=m.committed;assert(!amd_navi10_ring_commit(&r)&&m.committed==c0&&r.committed!=r.wptr);
    return 0;
}
