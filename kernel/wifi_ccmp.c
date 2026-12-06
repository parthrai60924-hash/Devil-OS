#include "wifi_ccmp.h"
#include "wifi_crypto.h"
#include "wifi_aes.h"
#define PN_MAX UINT64_C(0xffffffffffff)
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int equal(const uint8_t *a,const uint8_t *b,unsigned n){unsigned x=0;while(n--)x|=*a++^*b++;return !x;}
void wifi_ccmp_clear(wifi_ccmp *s){if(s)wifi_secure_zero(s,sizeof *s);}
int wifi_ccmp_install(wifi_ccmp *s,const uint8_t *key,unsigned index,uint64_t rx){
    if(!s||!key||index>3||rx>PN_MAX)return 0;
    if(s->valid&&equal(s->key,key,16))return 0;
    wifi_ccmp_clear(s);cp(s->key,key,16);s->index=index;s->rx_pn=rx;
    for(unsigned i=0;i<16;i++)s->rx_pn_tid[i]=rx;
    s->valid=1;return 1;
}
static int header_ok(const uint8_t *p,unsigned protected,unsigned fragment){
    return p[0]==8&&(p[1]&3)!=0&&(p[1]&3)!=3&&!(p[1]&0x80)&&(!fragment?(!(p[1]&4)&&!(p[22]&15)):(!(p[4]&1)&&!(p[10]&1)&&!((p[22]&15)==15&&(p[1]&4))))&&!!(p[1]&0x40)==protected;
}
static void material(const uint8_t *h,uint64_t pn,uint8_t *aad,uint8_t *nonce){
    aad[0]=h[0]&0x8f;aad[1]=h[1]&0xc7;
    cp(aad+2,h+4,18);aad[20]=h[22]&15;aad[21]=0;
    nonce[0]=0;cp(nonce+1,h+10,6);
    for(unsigned i=0;i<6;i++)nonce[7+i]=(uint8_t)(pn>>(40-8*i));
}
static size_t seal_data(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap,unsigned fragment){
    if(!s||!s->valid||!in||!out||in==out||n<(fragment?25u:32u)||n>1532||cap<n+16||s->tx_pn>=PN_MAX||!header_ok(in,0,fragment))return 0;
    uint64_t pn=++s->tx_pn;
    cp(out,in,24);out[1]|=0x40;
    out[24]=pn;out[25]=pn>>8;out[26]=0;out[27]=0x20|(s->index<<6);
    for(unsigned i=0;i<4;i++)out[28+i]=pn>>(16+8*i);
    uint8_t aad[22],nonce[13];material(out,pn,aad,nonce);
    if(!wifi_ccm_encrypt(s->key,nonce,aad,22,in+24,n-24,out+32,out+n+8))return 0;
    return n+16;
}
static size_t open_data(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap,unsigned fragment){
    if(!s||!s->valid||!in||!out||in==out||n<(fragment?41u:48u)||n>1548||cap<n-16||!header_ok(in,1,fragment)||in[26]||in[27]!=(0x20|(s->index<<6)))return 0;
    uint64_t pn=in[24]|(uint64_t)in[25]<<8;
    for(unsigned i=0;i<4;i++)pn|=(uint64_t)in[28+i]<<(16+8*i);
    if(pn<=s->rx_pn)return 0;
    uint8_t aad[22],nonce[13];material(in,pn,aad,nonce);
    if(!wifi_ccm_decrypt(s->key,nonce,aad,22,in+32,n-40,in+n-8,out+24))return 0;
    cp(out,in,24);out[1]&=~0x40u;s->rx_pn=pn;return n-16;
}

/* QoS data: AAD gains the masked QoS control (TID only) and the nonce priority
 * byte is the TID. Fragmentation (nonzero fragment number, more-fragments) and
 * A-MSDU frames are rejected rather than mishandled. */
size_t wifi_ccmp_open_qos(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!s||!s->valid||!in||!out||in==out||n<50||n>1550||cap<n-16||in[0]!=0x88||
       (in[1]&3)==0||(in[1]&3)==3||(in[1]&0x84)||!(in[1]&0x40)||(in[22]&15)||
       (in[24]&0x80)||in[28]||in[29]!=(0x20|(s->index<<6)))return 0;
    unsigned tid=in[24]&15;
    uint64_t pn=in[26]|(uint64_t)in[27]<<8;
    for(unsigned i=0;i<4;i++)pn|=(uint64_t)in[30+i]<<(16+8*i);
    uint64_t *last=tid?&s->rx_pn_tid[tid]:&s->rx_pn;
    if(pn<=*last)return 0;
    uint8_t aad[24],nonce[13];material(in,pn,aad,nonce);
    aad[22]=(uint8_t)tid;aad[23]=0;nonce[0]=(uint8_t)tid;
    if(!wifi_ccm_decrypt(s->key,nonce,aad,24,in+34,n-42,in+n-8,out+26))return 0;
    cp(out,in,26);out[1]&=~0x40u;*last=pn;return n-16;
}

/* CCMP management nonce uses bit 4 and retains the management subtype in AAD.
 * Only unfragmented unicast deauth/disassoc, 2-byte reason code. */
size_t wifi_ccmp_mgmt_open(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!s||!s->valid||s->index||!in||!out||in==out||(n!=42&&n!=44)||cap<n-16||
       ((n==42&&in[0]!=0xc0&&in[0]!=0xa0)||(n==44&&in[0]!=0xd0))||(in[1]&0x87)||!(in[1]&0x40)||
       (in[4]&1)||(in[22]&15)||in[26]||in[27]!=0x20)return 0;
    uint64_t pn=in[24]|(uint64_t)in[25]<<8;
    for(unsigned i=0;i<4;i++)pn|=(uint64_t)in[28+i]<<(16+8*i);
    if(pn<=s->rx_pn)return 0;
    uint8_t aad[22],nonce[13];material(in,pn,aad,nonce);aad[0]=in[0];nonce[0]=0x10;
    if(!wifi_ccm_decrypt(s->key,nonce,aad,22,in+32,n-40,in+n-8,out+24))return 0;
    cp(out,in,24);out[1]&=~0x40u;s->rx_pn=pn;return n-16;
}

/* Fixed-length SA Query action body only (category 8, request/response). */
size_t wifi_ccmp_mgmt_seal(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!s||!s->valid||s->index||!in||!out||in==out||n!=28||cap<44||in[0]!=0xd0||
       (in[1]&0xc7)||(in[4]&1)||(in[22]&15)||in[24]!=8||in[25]>1||s->tx_pn>=PN_MAX)return 0;
    uint64_t pn=++s->tx_pn;cp(out,in,24);out[1]|=0x40;
    out[24]=pn;out[25]=pn>>8;out[26]=0;out[27]=0x20;
    for(unsigned i=0;i<4;i++)out[28+i]=pn>>(16+8*i);
    uint8_t aad[22],nonce[13];material(out,pn,aad,nonce);aad[0]=out[0];nonce[0]=0x10;
    return wifi_ccm_encrypt(s->key,nonce,aad,22,in+24,4,out+32,out+36)?44:0;
}

/* QoS TX shares the monotonically increasing PN with all other TX frames. */
size_t wifi_ccmp_seal_qos(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!s||!s->valid||!in||!out||in==out||n<34||n>1534||cap<n+16||
       s->tx_pn>=PN_MAX||in[0]!=0x88||(in[1]&3)==0||(in[1]&3)==3||
       (in[1]&0xc4)||(in[22]&15)||(in[24]&0xf0)||in[25])return 0;
    unsigned tid=in[24]&15;
    uint64_t pn=++s->tx_pn;
    cp(out,in,26);out[1]|=0x40;
    out[26]=pn;out[27]=pn>>8;out[28]=0;out[29]=0x20|(s->index<<6);
    for(unsigned i=0;i<4;i++)out[30+i]=pn>>(16+8*i);
    uint8_t aad[24],nonce[13];material(out,pn,aad,nonce);
    aad[22]=(uint8_t)tid;aad[23]=0;nonce[0]=(uint8_t)tid;
    if(!wifi_ccm_encrypt(s->key,nonce,aad,24,in+26,n-26,out+34,out+n+8))return 0;
    return n+16;
}

size_t wifi_ccmp_seal(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){return seal_data(s,in,n,out,cap,0);}
size_t wifi_ccmp_open(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){return open_data(s,in,n,out,cap,0);}
size_t wifi_ccmp_seal_fragment(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){return s&&!s->index?seal_data(s,in,n,out,cap,1):0;}
size_t wifi_ccmp_open_fragment(wifi_ccmp *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){return s&&!s->index?open_data(s,in,n,out,cap,1):0;}
