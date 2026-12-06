#include "wifi_sa_query.h"
#include "wifi_crypto.h"
#include "random.h"
static void cp(uint8_t *d,const uint8_t *s,unsigned n){while(n--)*d++=*s++;}
static int eq(const uint8_t *a,const uint8_t *b,unsigned n){unsigned d=0;while(n--)d|=*a++^*b++;return !d;}
static size_t frame(wifi_wpa3_link *l,unsigned action,const uint8_t id[2],uint8_t *out,size_t cap){
    uint8_t p[28];wifi_secure_zero(p,sizeof p);p[0]=0xd0;
    cp(p+4,l->data.station.ap,6);cp(p+10,l->data.station.mac,6);cp(p+16,l->data.station.ap,6);
    unsigned seq=(l->data.station.seq++&4095)<<4;p[22]=seq;p[23]=seq>>8;
    p[24]=8;p[25]=action;cp(p+26,id,2);
    size_t r=wifi_ccmp_mgmt_seal(&l->management,p,sizeof p,out,cap);wifi_secure_zero(p,sizeof p);return r;
}
size_t wifi_sa_query_request(wifi_wpa3_link *l,wifi_sa_query *q,uint8_t *out,size_t cap){
    if(!l||!l->active||!q||!out||cap<44||q->attempts>=3)return 0;
    if(!q->active){if(!random_bytes(q->id,2))return 0;q->active=1;}
    size_t r=frame(l,0,q->id,out,cap);if(r)q->attempts++;return r;
}
int wifi_sa_query_receive(wifi_wpa3_link *l,wifi_sa_query *q,const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!l||!l->active||!q||!in||n!=44||in[0]!=0xd0||!eq(in+4,l->data.station.mac,6)||
       !eq(in+10,l->data.station.ap,6)||!eq(in+16,l->data.station.ap,6))return 0;
    uint8_t p[28];int r=0;
    if(wifi_ccmp_mgmt_open(&l->management,in,n,p,sizeof p)==28&&p[24]==8){
        if(p[25]==0&&out&&cap>=44&&frame(l,1,p+26,out,cap)==44)r=2;
        if(p[25]==1&&q->active&&eq(q->id,p+26,2)){wifi_secure_zero(q,sizeof *q);r=1;}
    }
    wifi_secure_zero(p,sizeof p);return r;
}
