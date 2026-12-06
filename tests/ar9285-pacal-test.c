#include <assert.h>
#include "ar9285_cal.h"
typedef struct {uint32_t r[0xa000/4];unsigned reads,writes,delays,abort;} mock;
static uint32_t rd(void *p,unsigned r){mock *m=p;if(r==0x7840)return (0x55u>>(6-m->reads++))&1;return m->r[r/4];}
static void wr(void *p,unsigned r,uint32_t v){mock *m=p;m->writes++;m->r[r/4]=v;}
static int delay(void *p,unsigned us){mock *m=p;assert(us);return ++m->delays!=m->abort;}
int main(void){
    static mock m;m.r[0x7044/4]=2;m.r[0x7834/4]=0x1234;m.r[0x7828/4]=0x100;m.r[0x7868/4]=0x12345678;
    ar9285_reset_io io={&m,rd,wr,delay};unsigned out=0;
    assert(!ar9285_pa_calibrate(&io,1,0,&out)&&!m.writes);
    assert(ar9285_pa_calibrate(&io,2,1,&out)==2&&!m.writes);
    assert(ar9285_pa_calibrate(&io,2,0,&out)==1&&out==0x55);
    assert(m.r[0x7834/4]==0x02a01234&&m.r[0x7828/4]==0x02000100);
    assert(m.r[0x7868/4]==0x12345678);
    m.abort=m.delays+1;
    assert(!ar9285_pa_calibrate(&io,2,0,&out)&&out==0x55);
    assert(m.r[0x7834/4]==0x02a01234&&m.r[0x7828/4]==0x02000100);
    return 0;
}
