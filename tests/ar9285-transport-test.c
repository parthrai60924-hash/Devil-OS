#include <assert.h>
#include <string.h>
#include "ar9285_transport.h"
typedef struct {uint32_t regs[0x9000/4];int master;ar9285_desc *txd;} mock;
static uint32_t rd(void *p,unsigned r){return ((mock *)p)->regs[r/4];}
static void wr(void *p,unsigned r,uint32_t v){
    mock *m=p;
    if(r==8){m->regs[2]=v==4?4:0;}
    else if(r==0x0840){assert(m->master);m->txd->word[15]=1;m->txd->word[23]=1;m->regs[r/4]=0;}
    else m->regs[r/4]=v;
}
static int delay(void *p,unsigned us){(void)p;return us!=0;}
static int master(void *p,int on){((mock *)p)->master=on;return 1;}
int main(void){
    static mock m;static ar9285_desc txd,rxd;static uint8_t tb[2048],rb[2048];
    m.txd=&txd;m.regs[0x7044/4]=2;
    ar9285_engine e={.io={&m,rd,wr,delay},.bus_master=master};
    ar9285_transport t={.engine=&e,.txd=&txd,.rxd=&rxd,.txbuf=tb,.rxbuf=rb,
        .txd_phys=0x1000,.rxd_phys=0x2000,.tx_phys=0x3000,.rx_phys=0x4000,
        .capacity=2048,.channel=1,.queue=0,.rate=0xb,.tries=3,.power=10,.duration=100};
    wifi_transport w;
    t.rx_phys=t.tx_phys;assert(!ar9285_transport_start(&t,&w));t.rx_phys=0x4000;
    assert(ar9285_transport_start(&t,&w)&&m.master);
    assert(w.channel(w.ctx,1)&&!w.channel(w.ctx,6));
    uint8_t frame[64]={8};assert(w.tx(w.ctx,frame,sizeof frame)&&!memcmp(tb,frame,sizeof frame));
    assert(!w.rx(w.ctx,frame,sizeof frame));
    memset(rb,0x5a,64);rxd.word[5]=64;rxd.word[12]=3;
    assert(w.rx(w.ctx,frame,sizeof frame)==60&&frame[0]==0x5a&&rxd.word[12]==0);
    assert(ar9285_transport_stop(&t)&&!m.master&&!t.active);
    assert(!w.tx(w.ctx,frame,sizeof frame));
    return 0;
}
