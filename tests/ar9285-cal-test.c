#include <assert.h>
#include "ar9285_cal.h"
typedef struct {uint32_t agc,adc;unsigned writes,waits;int stuck,fail;} mock;
static uint32_t rd(void *p,unsigned reg){mock *m=p;return reg==0x9860?m->agc:reg==0x982c?m->adc:UINT32_MAX;}
static void wr(void *p,unsigned reg,uint32_t v){mock *m=p;m->writes++;if(reg==0x9860)m->agc=v;else if(reg==0x982c)m->adc=v;else assert(0);}
static int delay(void *p,unsigned us){mock *m=p;assert(us==100);m->waits++;if(!m->stuck)m->agc&=~1u;return !m->fail;}
int main(void){
    mock m={.agc=0x8000,.adc=0x8000};ar9285_reset_io io={&m,rd,wr,delay};
    assert(ar9285_agc_calibrate(&io));assert(m.agc==0x8000&&m.adc==0x8000&&m.waits==1);
    m=(mock){.agc=2};assert(!ar9285_agc_calibrate(&io)&&!m.writes);
    m=(mock){.adc=0x8000,.stuck=1};assert(!ar9285_agc_calibrate(&io));assert(m.waits==100&&m.adc==0x8000);
    m=(mock){.stuck=1,.fail=1};assert(!ar9285_agc_calibrate(&io)&&m.waits==1);
    return 0;
}
