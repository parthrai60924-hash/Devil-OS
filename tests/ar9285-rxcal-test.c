#include <assert.h>
#include "ar9285_cal.h"
typedef struct {uint32_t r[0xa000/4];int stuck;} mock;
static uint32_t rd(void *p,unsigned r){return ((mock *)p)->r[r/4];}
static void wr(void *p,unsigned r,uint32_t v){((mock *)p)->r[r/4]=v;}
static int wait(void *p,unsigned us){mock *m=p;assert(us);if(!m->stuck){m->r[0x9920/4]&=~0x10000u;m->r[0x9860/4]&=~2u;}return 1;}
int main(void){
    static mock m;m.r[0x7044/4]=2;m.r[0x9c10/4]=8192;m.r[0x9c14/4]=8192;m.r[0x9c18/4]=128;
    ar9285_reset_io io={&m,rd,wr,wait};
    assert(ar9285_iq_calibrate(&io));assert((m.r[0x9920/4]&0xfff)==0xfc0);
    m.r[0x9864/4]=((uint32_t)(512-96))<<20;
    int dbm=0;assert(ar9285_noise_measure(&io,&dbm)&&dbm==-96);
    assert(ar9285_noise_load(&io,-96));
    assert((m.r[0x9864/4]&511)==412);
    ar9285_periodic_cal s;
    assert(ar9285_periodic_begin(&s,6,0));
    m.r[8/4]=4;
    assert(ar9285_periodic_poll(&s,&io,6,0)&&!s.count);
    m.r[8/4]=0;
    assert(ar9285_periodic_poll(&s,&io,6,1)&&s.valid&&s.filtered==-96);
    assert(ar9285_periodic_poll(&s,&io,6,500)&&s.count==1);
    m.r[0x9864/4]=((uint32_t)(512-100))<<20;
    assert(ar9285_periodic_poll(&s,&io,6,1001)&&s.count==2);
    m.r[0x9864/4]=((uint32_t)(512-98))<<20;
    assert(ar9285_periodic_poll(&s,&io,6,2001)&&s.filtered==-98);
    assert(ar9285_periodic_poll(&s,&io,6,30000)&&s.next_iq==60000);
    assert(!ar9285_periodic_poll(&s,&io,7,30001));
    m.stuck=1;
    assert(!ar9285_periodic_poll(&s,&io,6,31000)&&s.fault&&!s.valid);
    assert(!ar9285_noise_measure(&io,&dbm));assert(!ar9285_iq_calibrate(&io));
    return 0;
}
