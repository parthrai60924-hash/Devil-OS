#include <assert.h>
#include "ar9285_reset.h"
typedef struct {uint32_t host,wake,mac,rtc,status;unsigned writes,delays;int stuck,fail_delay;} fake;
static uint32_t rd(void *p,unsigned reg){
    fake *f=p;
    switch(reg){case 0x4000:return f->host;case 0x704c:return f->wake;
    case 0x7000:return f->mac;case 0x7040:return f->rtc;case 0x7044:return f->status;default:return UINT32_MAX;}
}
static void wr(void *p,unsigned reg,uint32_t v){
    fake *f=p;f->writes++;
    switch(reg){case 0x4000:f->host=v;break;case 0x704c:f->wake=v;break;
    case 0x7000:if(v||!f->stuck)f->mac=v;break;
    case 0x7040:f->rtc=v;f->status=v?2:1;break;default:assert(0);}
}
static int delay(void *p,unsigned us){fake *f=p;assert(us);f->delays++;return !f->fail_delay;}
int main(void){
    fake f={.status=2};ar9285_reset_io io={&f,rd,wr,delay};
    assert(ar9285_reset_sequence(&io,AR9285_RESET_WARM));assert(!f.host&&!f.mac&&f.wake==3);
    assert(ar9285_reset_sequence(&io,AR9285_RESET_COLD));
    f.status=1;assert(ar9285_reset_sequence(&io,AR9285_RESET_POWER_ON));assert(f.rtc==1&&f.status==2);
    f.stuck=1;assert(!ar9285_reset_sequence(&io,AR9285_RESET_WARM));assert(f.host==1);
    f=(fake){.status=2,.fail_delay=1};assert(!ar9285_reset_sequence(&io,AR9285_RESET_WARM));assert(f.host==1);
    f=(fake){.status=1};assert(!ar9285_reset_sequence(&io,AR9285_RESET_WARM));assert(f.delays==100);
    f=(fake){.host=1,.status=2};assert(!ar9285_reset_sequence(&io,AR9285_RESET_WARM));assert(!f.writes);
    return 0;
}
