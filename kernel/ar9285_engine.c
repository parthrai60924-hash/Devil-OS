#include "ar9285_engine.h"
/* AR9002 register reference: ath9k reg.h, mac.c. */
enum { CR=8,RXDP=12,IER=0x24,TXCFG=0x30,RXCFG=0x34,
       TXE=0x0840,TXD=0x0880,DIAG=0x8048,RTC=0x7044 };
#define RXE 4u
#define RXD 32u
#define BLOCK_RX 0x02000020u
static int valid(ar9285_engine *e){
    return e&&e->io.read&&e->io.write&&e->io.delay&&e->bus_master;
}
static uint32_t rd(ar9285_engine *e,unsigned r){return e->io.read(e->io.ctx,r);}
static void wr(ar9285_engine *e,unsigned r,uint32_t v){e->io.write(e->io.ctx,r,v);}
static int checked(ar9285_engine *e,unsigned r,uint32_t v){
    wr(e,r,v);return rd(e,r)==v;
}
static int wait_idle(ar9285_engine *e){
    for(unsigned i=0;i<100;i++){
        uint32_t c=rd(e,CR),q=rd(e,TXE);
        if(c==UINT32_MAX||q==UINT32_MAX)return 0;
        if(!(c&RXE)&&!(q&0x3ff))return 1;
        if(!e->io.delay(e->io.ctx,100))return 0;
    }
    return 0;
}
int ar9285_dma_stop(ar9285_engine *e){
    if(!valid(e))return 0;
    if(e->state==AR9285_DMA_OFF)return 1;
    uint32_t d=rd(e,DIAG);
    int ok=d!=UINT32_MAX;
    if(ok)wr(e,DIAG,d|BLOCK_RX);
    wr(e,IER,0);wr(e,TXD,0x3ff);wr(e,CR,RXD);
    int idle=wait_idle(e);
    int disabled=e->bus_master(e->io.ctx,0);
    if(!ok||!idle||!disabled){e->state=AR9285_DMA_FAULT;return 0;}
    __asm__ volatile("mfence":::"memory");
    e->state=AR9285_DMA_OFF;return 1;
}
int ar9285_dma_start(ar9285_engine *e,uint64_t rx){
    if(!valid(e)||e->state!=AR9285_DMA_OFF||!rx||(rx&3)||
       rx>UINT32_MAX-95u)return 0;
    uint32_t rtc=rd(e,RTC),c=rd(e,CR),q=rd(e,TXE);
    uint32_t d=rd(e,DIAG),t=rd(e,TXCFG),r=rd(e,RXCFG);
    if(rtc==UINT32_MAX||(rtc&15)!=2||c==UINT32_MAX||(c&RXE)||
       q!=0||d==UINT32_MAX||t==UINT32_MAX||r==UINT32_MAX)return 0;
    if(!e->bus_master(e->io.ctx,0)){e->state=AR9285_DMA_FAULT;return 0;}
    e->state=AR9285_DMA_FAULT;
    if(!checked(e,IER,0)||!checked(e,DIAG,d|BLOCK_RX)||
       !checked(e,TXCFG,(t&~7u)|4)||!checked(e,RXCFG,(r&~7u)|4))goto fail;
    wr(e,TXD,0);
    __asm__ volatile("mfence":::"memory");
    if(!checked(e,RXDP,(uint32_t)rx)||!e->bus_master(e->io.ctx,1))goto fail;
    wr(e,CR,RXE);
    for(unsigned i=0;i<100;i++){
        c=rd(e,CR);
        if(c==UINT32_MAX)break;
        if(c&RXE){e->state=AR9285_DMA_ACTIVE;return 1;}
        if(!e->io.delay(e->io.ctx,100))break;
    }
fail:
    (void)ar9285_dma_stop(e);return 0;
}
