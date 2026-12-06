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
    m.r[0x9864/4]=((uint32_t)(512-96))<<19;
    int dbm=0;assert(ar9285_noise_measure(&io,&dbm)&&dbm==-96);
    m.stuck=1;assert(!ar9285_noise_measure(&io,&dbm));assert(!ar9285_iq_calibrate(&io));
    return 0;
}
