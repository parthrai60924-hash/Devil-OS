#include "wifi_link.h"
#include "wifi_crypto.h"
static int eq(const uint8_t *a,const uint8_t *b,unsigned n){while(n--)if(*a++!=*b++)return 0;return 1;}
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
void wifi_link_clear(wifi_link *l){if(l)wifi_secure_zero(l,sizeof *l);}
int wifi_link_activate(wifi_link *l,const wifi_wpa2 *w,uint64_t rsc,int sent){
    if(!l||!w||l->ready||l->pairwise.valid||l->group.valid||!sent||w->state!=3||
       l->station.state!=WIFI_KEY_WAIT||!eq(l->station.mac,w->sta,6)||!eq(l->station.ap,w->ap,6)||!w->gtk_index)return 0;
    if(!wifi_ccmp_install(&l->pairwise,w->ptk+32,0,0))return 0;
    if(!wifi_ccmp_install(&l->group,w->gtk,w->gtk_index,rsc)){wifi_ccmp_clear(&l->pairwise);return 0;}
    l->ready=1;return 1;
}
static const uint8_t snap[]={0xaa,0xaa,3,0,0,0};
size_t wifi_link_tx(wifi_link *l,const uint8_t *eth,size_t n,uint8_t *out,size_t cap){
    if(!l||!l->ready||l->station.state!=WIFI_KEY_WAIT||!eth||!out||n<14||n>1514||cap<n+34||eth[12]<6||!eq(eth+6,l->station.mac,6))return 0;
    uint8_t p[1532];wifi_secure_zero(p,24);p[0]=8;p[1]=1;cp(p+4,l->station.ap,6);cp(p+10,l->station.mac,6);cp(p+16,eth,6);
    unsigned seq=(l->station.seq++&4095)<<4;p[22]=seq;p[23]=seq>>8;
    cp(p+24,snap,6);cp(p+30,eth+12,n-12);
    size_t len=wifi_ccmp_seal(&l->pairwise,p,n+18,out,cap);wifi_secure_zero(p,sizeof p);return len;
}
size_t wifi_link_rx(wifi_link *l,const uint8_t *in,size_t n,uint8_t *eth,size_t cap){
    if(!l||!l->ready||l->station.state!=WIFI_KEY_WAIT||!in||!eth||n<48||n>1550||cap<n-34||
       (in[1]&3)!=2||!eq(in+10,l->station.ap,6)||(!(in[4]&1)&&!eq(in+4,l->station.mac,6)))return 0;
    uint8_t p[1536];wifi_ccmp *k=(in[4]&1)?&l->group:&l->pairwise;
    if(in[0]==0x88){
        /* QoS data: 26-byte header, so SNAP ends at 32 and the EtherType follows. */
        size_t len=wifi_ccmp_open_qos(k,in,n,p,sizeof p);
        if(len<34||!eq(p+26,snap,6)||p[32]<6){wifi_secure_zero(p,sizeof p);return 0;}
        cp(eth,p+4,6);cp(eth+6,p+16,6);cp(eth+12,p+32,len-32);wifi_secure_zero(p,sizeof p);return len-20;
    }
    if(n>1548){return 0;}
    size_t len=wifi_ccmp_open(k,in,n,p,sizeof p);
    if(len<32||!eq(p+24,snap,6)||p[30]<6){wifi_secure_zero(p,sizeof p);return 0;}
    cp(eth,p+4,6);cp(eth+6,p+16,6);cp(eth+12,p+30,len-30);wifi_secure_zero(p,sizeof p);return len-18;
}

/* Explicit QoS path: caller must establish peer QoS capability first. */
size_t wifi_link_tx_qos(wifi_link *l,const uint8_t *eth,size_t n,unsigned tid,uint8_t *out,size_t cap){
    if(!l||!l->ready||l->station.state!=WIFI_KEY_WAIT||!eth||!out||
       n<14||n>1514||cap<n+36||tid>7||eth[12]<6||!eq(eth+6,l->station.mac,6))return 0;
    uint8_t p[1534];wifi_secure_zero(p,26);p[0]=0x88;p[1]=1;
    cp(p+4,l->station.ap,6);cp(p+10,l->station.mac,6);cp(p+16,eth,6);
    unsigned seq=(l->station.seq++&4095)<<4;p[22]=seq;p[23]=seq>>8;p[24]=(uint8_t)tid;
    cp(p+26,snap,6);cp(p+32,eth+12,n-12);
    size_t len=wifi_ccmp_seal_qos(&l->pairwise,p,n+20,out,cap);
    wifi_secure_zero(p,sizeof p);return len;
}

int wifi_link_tx_fragments(wifi_link *l,const uint8_t *eth,size_t n,size_t limit,int (*send)(void *,const uint8_t *,size_t),void *ctx){
    if(!l||!l->ready||l->station.state!=WIFI_KEY_WAIT||!eth||!send||n<14||n>1514||eth[12]<6||!eq(eth+6,l->station.mac,6))return 0;
    uint8_t p[1532],part[1532],wire[1548];int ok=0;
    wifi_secure_zero(p,24);p[0]=8;p[1]=1;cp(p+4,l->station.ap,6);cp(p+10,l->station.mac,6);cp(p+16,eth,6);
    unsigned seq=(l->station.seq++&4095)<<4;p[22]=seq;p[23]=seq>>8;
    cp(p+24,snap,6);cp(p+30,eth+12,n-12);
    unsigned count=wifi_frag_count(p,n+18,limit);
    if(!count||l->pairwise.tx_pn>UINT64_C(0xffffffffffff)-count)goto done;
    for(unsigned i=0;i<count;i++){
        size_t a=wifi_frag_make(p,n+18,limit,i,part,sizeof part);
        size_t b=a?wifi_ccmp_seal_fragment(&l->pairwise,part,a,wire,sizeof wire):0;
        if(!b||!send(ctx,wire,b))goto done;
    }
    ok=1;
done:
    wifi_secure_zero(p,sizeof p);wifi_secure_zero(part,sizeof part);wifi_secure_zero(wire,sizeof wire);return ok;
}
size_t wifi_link_rx_timed(wifi_link *l,const uint8_t *in,size_t n,uint64_t now,uint8_t *eth,size_t cap){
    if(!l||!l->ready||!in||!eth||n<24)return 0;
    if(in[0]!=8||(!(in[1]&4)&&!(in[22]&15))){
        size_t e=wifi_link_rx(l,in,n,eth,cap);
        if(e&&in[0]==8&&!(in[4]&1))wifi_frag_clear(&l->fragments);
        return e;
    }
    if(l->station.state!=WIFI_KEY_WAIT||n<41||n>1548||(in[1]&3)!=2||
       !eq(in+10,l->station.ap,6)||!eq(in+4,l->station.mac,6))return 0;
    uint8_t p[1532],whole[1532];size_t result=0;
    size_t len=wifi_ccmp_open_fragment(&l->pairwise,in,n,p,sizeof p);
    if(!len)goto done;
    /* The pairwise commit clears the reassembly cache before accepting a new key. */
    len=wifi_frag_feed(&l->fragments,p,len,l->pairwise.rx_pn,1,now,whole,sizeof whole);
    if(len<32||cap<len-18||!eq(whole+24,snap,6)||whole[30]<6)goto done;
    cp(eth,whole+4,6);cp(eth+6,whole+16,6);cp(eth+12,whole+30,len-30);result=len-18;
done:
    wifi_secure_zero(p,sizeof p);wifi_secure_zero(whole,sizeof whole);return result;
}
