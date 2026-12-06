#include <assert.h>
#include "ar9285_power.h"
typedef struct {uint32_t rate[4];unsigned writes;int fail;} mock;
static int idx(unsigned r){switch(r){case 0x9934:return 0;case 0x9938:return 1;case 0xa234:return 2;case 0xa238:return 3;default:return -1;}}
static uint32_t rd(void *ctx,unsigned r){mock *m=ctx;int i=idx(r);if(i>=0)return m->rate[i];if(r==0x7044)return 2;if(r==0x0008||r==0x0840)return 0;return UINT32_MAX;}
static void wr(void *ctx,unsigned r,uint32_t v){mock *m=ctx;int i=idx(r);assert(i>=0);m->writes++;if(!m->fail)m->rate[i]=v;}
int main(void){
    ar9285_info b={.regdomain={1,2}};
    ar9285_power_policy p={.regdomain={1,2},.board_channels=1,.local_channels=1,.board_max={30},.local_eirp={40},.antenna_gain=4};
    ar9285_rate_power r={.channel=1};for(unsigned i=0;i<16;i++)r.rate_target[i]=i+20;
    uint32_t w[4];assert(ar9285_power_words(&b,&p,&r,50,w));
    assert(w[0]==0x21201f1eu&&w[3]==0x28282828u);
    mock m={0};ar9285_reset_io io={&m,rd,wr,0};
    assert(ar9285_program_legacy_power(&io,&b,&p,&r,50));assert(m.writes==4&&m.rate[0]==w[0]);
    p.passive_channels=1;assert(!ar9285_program_legacy_power(&io,&b,&p,&r,50)&&m.writes==4);
    p.passive_channels=0;r.rate_target[0]=-11;assert(!ar9285_power_words(&b,&p,&r,50,w));
    r.rate_target[0]=20;m=(mock){.fail=1};assert(!ar9285_program_legacy_power(&io,&b,&p,&r,50)&&m.writes==1);
    return 0;
}
