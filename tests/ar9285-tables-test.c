#include <assert.h>
#include "ar9285_tables.h"
typedef struct {uint32_t reg[0xb000/4];uint8_t raw[376];unsigned writes;} mock;
static uint32_t rd(void *p,unsigned r){return ((mock *)p)->reg[r/4];}
static void wr(void *p,unsigned r,uint32_t v){mock *m=p;m->reg[r/4]=v;m->writes++;}
static int eep(void *p,unsigned i,uint16_t *v){mock *m=p;if(!i){*v=0xa55a;return 1;}if(i<64||i>=252)return 0;i=(i-64)*2;*v=m->raw[i]|((uint16_t)m->raw[i+1]<<8);return 1;}
int main(void){
    static mock m; m.reg[0x7044/4]=2;ar9285_reset_io io={&m,rd,wr,0};
    m.raw[0]=120;m.raw[1]=1;m.raw[4]=2;m.raw[5]=0xe0;m.raw[6]=2;m.raw[18]=m.raw[19]=1;
    m.raw[72]=8;m.raw[76]=4;m.raw[82]=2;
    m.raw[120]=112;m.raw[121]=m.raw[122]=255;
    for(unsigned i=0;i<5;i++){m.raw[123+i]=10+i;m.raw[133+i]=20+i;}
    unsigned offsets[]={183,198,213,240},strides[]={5,5,9,9};
    for(unsigned i=0;i<4;i++){unsigned o=offsets[i],s=strides[i];m.raw[o]=112;m.raw[o+s]=m.raw[o+2*s]=255;}
    uint16_t x=0xffff;for(unsigned i=0;i<376;i+=2)x^=m.raw[i]|((uint16_t)m.raw[i+1]<<8);
    m.raw[2]=x;m.raw[3]=x>>8;
    ar9285_tables t;assert(ar9285_read_tables(eep,&m,&t)&&t.gain_mask==8);
    m.raw[123]^=1;assert(!ar9285_read_tables(eep,&m,&t));
    ar9285_pdadc d={.gains={3,0},.count=1,.overlap=4,.boundary={20,20,20,20}};
    d.pdadc[0]=1;d.pdadc[1]=2;d.pdadc[2]=3;d.pdadc[3]=4;
    assert(ar9285_program_pdadc(&io,&d)&&m.reg[0xa280/4]==0x04030201&&m.writes==34);
    d.boundary[1]=10;assert(!ar9285_program_pdadc(&io,&d)&&m.writes==34);
    ar9285_info b={.regdomain={1,2}};ar9285_power_policy p={.regdomain={1,2},.board_channels=17,.local_channels=17,.board_max={30,0,0,0,30},.local_eirp={30,0,0,0,30}};
    ar9285_ht_power h={.primary=1,.secondary=5,.delta=2};for(unsigned i=0;i<20;i++)h.target[i]=30;
    assert(ar9285_program_ht_power(&io,&b,&p,&h,30,20));
    assert(m.reg[0xa38c/4]==0x1e1e1e1e&&m.reg[0xa3cc/4]==0x20202020);
    p.passive_channels=16;assert(!ar9285_program_ht_power(&io,&b,&p,&h,30,20));
    ar9285_tables c={.channel_bin={112,122,255},.gain_mask=8,.overlap=2};
    for(unsigned p=0;p<2;p++)for(unsigned k=0;k<5;k++){
        c.power[p][0][k]=20+4*k;c.vpd[p][0][k]=40+8*k+10*p;
    }
    ar9285_pdadc generated;
    assert(ar9285_generate_pdadc(&c,2,&generated));
    assert(generated.count==1&&generated.gains[0]==3&&generated.boundary[0]==18&&generated.boundary[1]==58);
    assert(generated.pdadc[10]==45&&generated.pdadc[18]==77&&generated.pdadc[127]==85);
    assert(ar9285_generate_pdadc(&c,1,&generated)&&generated.pdadc[10]==40);
    assert(ar9285_generate_pdadc(&c,13,&generated)&&generated.pdadc[10]==50);
    c.power[1][0][1]=20;assert(!ar9285_generate_pdadc(&c,2,&generated));
    assert(!ar9285_generate_pdadc(&c,14,&generated));
    return 0;
}
