#include "ar9285_transport.h"
/* AR9002 legacy queue and receive registers, ath9k reg.h/mac.h.
 * Single-frame polling implementation; no aggregation, interrupt or HT TX. */
enum { CR=8,TXE=0x0840,TXD=0x0880,DIAG=0x8048,TXDP=0x0800,QSTS=0x0a00 };
#define BLOCK_RX 0x02000020u
static uint32_t rd(ar9285_transport *t,unsigned r){return t->engine->io.read(t->engine->io.ctx,r);}
static void wr(ar9285_transport *t,unsigned r,uint32_t v){t->engine->io.write(t->engine->io.ctx,r,v);}
static int delay(ar9285_transport *t){return t->engine->io.delay(t->engine->io.ctx,100);}
static int range(uint64_t a,unsigned n){return a&&!(a&3)&&n&&a<=UINT32_MAX&&n-1<=UINT32_MAX-a;}
static int overlap(uint64_t a,unsigned n,uint64_t b,unsigned m){return a<b+m&&b<a+n;}
static void cp(uint8_t *d,const uint8_t *s,unsigned n){while(n--)*d++=*s++;}
static int unblocked(ar9285_transport *t){
    uint32_t d=rd(t,DIAG);
    if(d==UINT32_MAX)return 0;
    wr(t,DIAG,d&~BLOCK_RX);
    return rd(t,DIAG)==(d&~BLOCK_RX);
}
int ar9285_transport_stop(ar9285_transport *t){
    if(!t||!t->engine)return 0;
    t->active=0;
    return ar9285_dma_stop(t->engine);
}
static int arm_rx(ar9285_transport *t){
    if(!ar9285_rx_prepare(t->rxd,t->rx_phys,0,t->capacity)||
       !ar9285_dma_start(t->engine,t->rxd_phys))return 0;
    if(!unblocked(t)){(void)ar9285_dma_stop(t->engine);return 0;}
    return 1;
}
/* Serialized manager poll: preserve a completed RX frame by deferring
 * maintenance until it has been consumed. Never calibrate with DMA on. */
static int runtime_poll(void *ctx,uint64_t now){
    ar9285_transport *t=ctx;
    if(!t||!t->active||t->engine->state!=AR9285_DMA_ACTIVE)return 0;
    if(!t->periodic_started){
        if(!ar9285_periodic_begin(&t->periodic,t->channel,now))goto fail;
        t->periodic_started=1;
    }
    ar9285_periodic_cal *p=&t->periodic;
    if(now<p->last_ms||p->fault||p->channel!=t->channel)goto fail;
    p->last_ms=now;
    if(now<p->next_nf&&now<p->next_iq)return 1;
    unsigned n=0;
    if(ar9285_rx_result(t->rxd,t->capacity,&n))return 1;
    uint32_t q=rd(t,TXE);
    if(q==UINT32_MAX)goto fail;
    if(q)return 1;
    if(!ar9285_dma_stop(t->engine))goto fail;
    if(!ar9285_periodic_poll(p,&t->engine->io,t->channel,now))goto fail;
    if(!arm_rx(t))goto fail;
    return 1;
fail:
    t->periodic.fault=1;
    t->periodic.valid=0;
    (void)ar9285_transport_stop(t);
    return 0;
}
static int channel(void *ctx,unsigned ch){ar9285_transport *t=ctx;return t->active&&ch==t->channel;}
static int tx(void *ctx,const uint8_t *frame,size_t n){
    ar9285_transport *t=ctx;
    if(!t->active||t->engine->state!=AR9285_DMA_ACTIVE||!frame||n<24||n>t->capacity||n>4091)return 0;
    unsigned bit=1u<<t->queue,reg=TXDP+4*t->queue;
    uint32_t q=rd(t,TXE),s=rd(t,QSTS+4*t->queue);
    if(q==UINT32_MAX||s==UINT32_MAX||(q&bit)||(s&3))return 0;
    if(!ar9285_tx_prepare(t->txd,t->tx_phys,(unsigned)n,t->rate,t->tries,t->power,t->duration))return 0;
    cp(t->txbuf,frame,(unsigned)n);
    __asm__ volatile("mfence":::"memory");
    wr(t,TXD,0);wr(t,reg,(uint32_t)t->txd_phys);
    if(rd(t,reg)!=(uint32_t)t->txd_phys)goto fault;
    wr(t,TXE,bit);
    for(unsigned i=0;i<100;i++){
        int result=ar9285_tx_result(t->txd);
        q=rd(t,TXE);s=rd(t,QSTS+4*t->queue);
        if(q==UINT32_MAX||s==UINT32_MAX)break;
        if(result&&!(q&bit)&&!(s&3))return result>0;
        if(!delay(t))break;
    }
fault:
    (void)ar9285_transport_stop(t);return 0;
}
static size_t rx(void *ctx,uint8_t *frame,size_t cap){
    ar9285_transport *t=ctx;
    if(!t->active||t->engine->state!=AR9285_DMA_ACTIVE||!frame)return 0;
    unsigned n=0;int result=ar9285_rx_result(t->rxd,t->capacity,&n);
    if(!result)return 0;
    /* Stop before recycling a descriptor or copying from the DMA buffer. */
    if(!ar9285_dma_stop(t->engine)){t->active=0;return 0;}
    if(result>0&&n<=cap)cp(frame,t->rxbuf,n);else n=0;
    if(!arm_rx(t)){t->active=0;return 0;}
    return n;
}
int ar9285_transport_start(ar9285_transport *t,wifi_transport *out){
    if(!t||!out||!t->engine||t->active||!t->txd||!t->rxd||!t->txbuf||!t->rxbuf||
       t->channel<1||t->channel>13||t->queue>=10||t->capacity<1600||t->capacity>4091||
       !range(t->txd_phys,96)||!range(t->rxd_phys,96)||
       !range(t->tx_phys,t->capacity)||!range(t->rx_phys,t->capacity))return 0;
    uint64_t a[4]={t->txd_phys,t->rxd_phys,t->tx_phys,t->rx_phys};
    unsigned len[4]={96,96,t->capacity,t->capacity};
    for(unsigned i=0;i<4;i++)for(unsigned j=i+1;j<4;j++)if(overlap(a[i],len[i],a[j],len[j]))return 0;
    if(!ar9285_tx_prepare(t->txd,t->tx_phys,24,t->rate,t->tries,t->power,t->duration))return 0;
    if(!arm_rx(t))return 0;
    t->periodic_started=0;
    t->active=1;*out=(wifi_transport){t,tx,rx,channel,runtime_poll};return 1;
}
