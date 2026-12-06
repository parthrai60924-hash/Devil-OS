/* Register field reference: ath9k mac.h and ar9002_phy.c.
 * Independent bounded descriptor helpers, not a running radio driver. */
#include "ar9285_dma.h"
_Static_assert(sizeof(ar9285_desc)==96,"AR9002 descriptor size");
static int addr_ok(uint64_t addr,unsigned len){return addr&&addr<=UINT32_MAX&&len&&len-1<=UINT32_MAX-addr;}
static void zero(ar9285_desc *d){for(unsigned i=0;i<24;i++)d->word[i]=0;}
int ar9285_rx_prepare(ar9285_desc *d,uint64_t buf,uint64_t next,unsigned cap){
    if(!d||cap<64||cap>4095||!addr_ok(buf,cap)||(buf&3)||
       (next&&(!addr_ok(next,96)||(next&3))))return 0;
    zero(d);d->word[0]=(uint32_t)next;d->word[1]=(uint32_t)buf;d->word[3]=cap;
    return 1;
}
static int legacy_rate(unsigned rate){
    return (rate>=8&&rate<=15)||rate==0x1b||rate==0x1a||rate==0x19||rate==0x18;
}
int ar9285_tx_prepare(ar9285_desc *d,uint64_t buf,unsigned n,unsigned rate,unsigned tries,unsigned power,unsigned duration){
    if(!d||n<24||n>4091||!addr_ok(buf,n)||(buf&3)||!legacy_rate(rate)||
       !tries||tries>15||power>63||duration>32767)return 0;
    zero(d);d->word[1]=(uint32_t)buf;
    d->word[2]=(n+4)|(power<<16); /* frame length includes hardware FCS */
    d->word[3]=n;
    d->word[4]=(tries<<16)|0x8000;
    d->word[5]=rate;d->word[6]=duration;d->word[9]=4; /* single TX chain */
    return 1;
}
/* Return 0 while pending, 1 for valid completion, -1 for failure. */
int ar9285_rx_result(const ar9285_desc *d,unsigned cap,unsigned *length){
    if(!d||!length||cap>4095)return -1;
    uint32_t flags=d->word[12];
    if(!(flags&1))return 0;
    __asm__ volatile("lfence":::"memory");
    unsigned n=d->word[5]&0xfff;
    if(!(flags&2)||(flags&0xc007007c)||(d->word[5]&0x1000)||n<28||n>cap)return -1;
    *length=n-4;return 1; /* strip FCS; no chained or aggregated frames */
}
int ar9285_tx_result(const ar9285_desc *d){
    if(!d)return -1;
    if(!(d->word[23]&1))return 0;
    __asm__ volatile("lfence":::"memory");
    return (d->word[15]&1)&&!(d->word[15]&0x000f000e)?1:-1;
}
/* 20 MHz 2.4 GHz fractional synthesizer calculation, channels 1..13.
 * This does not grant regulatory permission, calibrate, or write registers. */
int ar9285_channel_word(unsigned channel,uint32_t old,uint32_t *word,unsigned *mhz){
    if(!word||!mhz||channel<1||channel>13)return 0;
    unsigned f=2407+5*channel;
    uint32_t fraction=(uint32_t)(((uint64_t)f*131072)/30);
    *word=(old&0xc0000000u)|0x30000000u|fraction;*mhz=f;return 1;
}
