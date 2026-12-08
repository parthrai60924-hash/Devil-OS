#include <assert.h>
#include "ar9285_cal.h"
typedef struct {uint32_t r[0xb000/4];unsigned starts,delay_count,stuck;} mock;
static uint32_t rd(void *p,unsigned r){return ((mock *)p)->r[r/4];}
static void wr(void *p,unsigned r,uint32_t v){
    mock *m=p;
    if(r==0x9860&&(v&1))m->starts++;
    m->r[r/4]=v;
}
static int delay(void *p,unsigned us){
    mock *m=p;assert(us);m->delay_count++;
    if(!m->stuck)m->r[0x9860/4]&=~1u;
    return 1;
}
int main(void){
    static mock m;m.r[0x7044/4]=2;m.r[0xa358/4]=0x10;
    m.r[0x9804/4]=0x20;m.r[0xa258/4]=0x100;m.r[0x9860/4]=0x200;
    m.r[0x982c/4]=0x8000;
    /* Valid CLC table: one gain group with non-zero I and Q corrections. */
    m.r[0xa35c/4]=0x00100040u;
    ar9285_reset_io io={&m,rd,wr,delay};
    assert(!ar9285_cl_calibrate(&io,1,0)&&!m.starts);
    assert(ar9285_cl_calibrate(&io,2,0)&&m.starts==1);
    assert(ar9285_cl_calibrate(&io,2,1)&&m.starts==3);
    assert(m.r[0xa358/4]==0x10&&m.r[0x9804/4]==0x20&&m.r[0xa258/4]==0x100);
    assert(m.r[0x9860/4]==0x200&&m.r[0x982c/4]==0x8000);
    /* Quality gate: an all-zero correction table must be rejected. */
    m.r[0xa35c/4]=0;
    assert(!ar9285_cl_calibrate(&io,2,1));
    m.r[0xa35c/4]=0x00100040u;
    m.stuck=1;assert(!ar9285_cl_calibrate(&io,2,1)&&m.starts==6);
    assert(m.r[0x9860/4]==0x200&&m.r[0xa358/4]==0x10);
    return 0;
}
