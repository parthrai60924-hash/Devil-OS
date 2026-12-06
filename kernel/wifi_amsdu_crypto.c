#include "wifi_amsdu_crypto.h"
#include "wifi_aes.h"
#include "wifi_crypto.h"
#define PN_MAX UINT64_C(0xffffffffffff)
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int eq(const uint8_t *a,const uint8_t *b,unsigned n){unsigned x=0;while(n--)x|=*a++^*b++;return !x;}
static int ready(wifi_link *l,unsigned spp,size_t max){
    return l&&l->ready&&l->station.state==WIFI_KEY_WAIT&&l->pairwise.valid&&
        !l->pairwise.index&&spp==1&&max>=22&&max<=3839;
}
/* SPP authenticates the A-MSDU Present bit in QoS AAD, in addition to TID. */
static void material(const uint8_t *h,uint64_t pn,uint8_t aad[24],uint8_t nonce[13]){
    aad[0]=h[0]&0x8f;aad[1]=h[1]&0xc7;
    cp(aad+2,h+4,18);aad[20]=h[22]&15;aad[21]=0;
    aad[22]=h[24]&0x8f;aad[23]=0;
    nonce[0]=h[24]&15;cp(nonce+1,h+10,6);
    for(unsigned i=0;i<6;i++)nonce[7+i]=(uint8_t)(pn>>(40-8*i));
}
size_t wifi_amsdu_encrypt(wifi_link *l,unsigned spp,size_t max,unsigned tid,
    const wifi_amsdu_frame *frames,unsigned count,uint8_t *out,size_t cap){
    if(!ready(l,spp,max)||!frames||!out||!count||count>16||tid>7||
       l->pairwise.tx_pn>=PN_MAX||cap<64)return 0;
    for(unsigned i=0;i<count;i++){
        if(!frames[i].frame||frames[i].len<14||
           !eq(frames[i].frame+6,l->station.mac,6))return 0;
    }
    uint8_t body[3839];
    size_t n=wifi_amsdu_pack(frames,count,body,max);
    if(!n||cap<n+42){wifi_secure_zero(body,sizeof body);return 0;}
    wifi_secure_zero(out,34);out[0]=0x88;out[1]=0x41;
    cp(out+4,l->station.ap,6);cp(out+10,l->station.mac,6);cp(out+16,l->station.ap,6);
    unsigned seq=(l->station.seq++&4095)<<4;out[22]=seq;out[23]=seq>>8;
    out[24]=(uint8_t)(tid|0x80);
    uint64_t pn=++l->pairwise.tx_pn;
    out[26]=pn;out[27]=pn>>8;out[29]=0x20;
    for(unsigned i=0;i<4;i++)out[30+i]=pn>>(16+8*i);
    uint8_t aad[24],nonce[13];material(out,pn,aad,nonce);
    int ok=wifi_ccm_encrypt(l->pairwise.key,nonce,aad,24,body,n,out+34,out+34+n);
    wifi_secure_zero(body,sizeof body);
    return ok?n+42:0;
}
size_t wifi_amsdu_decrypt(wifi_link *l,unsigned spp,size_t max,
    const uint8_t *in,size_t n,uint8_t *out,size_t cap,unsigned *count){
    if(count)*count=0;
    if(!ready(l,spp,max)||!in||!out||!count||in==out||n<64||n>max+42||
       cap<n-42||in[0]!=0x88||(in[1]&0xc7)!=0x42||(in[22]&15)||
       (in[24]&0xf8)!=0x80||in[25]||in[28]||in[29]!=0x20||
       !eq(in+4,l->station.mac,6)||!eq(in+10,l->station.ap,6))return 0;
    unsigned tid=in[24]&7;
    uint64_t pn=in[26]|(uint64_t)in[27]<<8;
    for(unsigned i=0;i<4;i++)pn|=(uint64_t)in[30+i]<<(16+8*i);
    uint64_t *last=tid?&l->pairwise.rx_pn_tid[tid]:&l->pairwise.rx_pn;
    if(pn<=*last)return 0;
    uint8_t aad[24],nonce[13];material(in,pn,aad,nonce);
    size_t body=n-42;
    if(!wifi_ccm_decrypt(l->pairwise.key,nonce,aad,24,in+34,body,in+n-8,out))return 0;
    *last=pn;
    unsigned c=0;
    if(!wifi_amsdu_validate(out,body,&c))goto reject;
    /* Restrict this station implementation to its own unicast destination.
     * Reject the entire aggregate before returning any subframe. */
    size_t pos=0;
    for(unsigned i=0;i<c;i++){
        if(!eq(out+pos,l->station.mac,6))goto reject;
        unsigned len=((unsigned)out[pos+12]<<8)|out[pos+13];
        pos=(pos+14+len+3)&~(size_t)3;
    }
    *count=c;return body;
reject:
    wifi_secure_zero(out,body);return 0;
}
