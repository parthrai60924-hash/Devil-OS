#include "wifi_wpa3_station.h"
#include "wifi_crypto.h"
static const uint8_t rsn[]={48,26,1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,8,192,0,0,0,0,15,172,6};
static const uint8_t rates[]={1,4,0x82,0x84,0x8b,0x96,50,4,12,24,48,108};
static const uint8_t snap[]={0xaa,0xaa,3,0,0,0,0x88,0x8e};
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int eq(const uint8_t *a,const uint8_t *b,size_t n){unsigned v=0;while(n--)v|=*a++^*b++;return !v;}
static unsigned le16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static int unicast(const uint8_t *p){unsigned x=0;for(unsigned i=0;i<6;i++)x|=p[i];return x&&!(p[0]&1);}
void wifi_wpa3_station_clear(wifi_wpa3_station *s){if(s){wifi_sae_auth_clear(&s->auth);wifi_secure_zero(s,sizeof *s);}}
static void header(wifi_station *s,uint8_t *p,unsigned f,unsigned ds){
    wifi_secure_zero(p,24);p[0]=f;p[1]=ds;cp(p+4,s->ap,6);cp(p+10,s->mac,6);cp(p+16,s->ap,6);
    unsigned seq=(s->seq++&4095)<<4;p[22]=seq;p[23]=seq>>8;
}
static int beacon_ok(const uint8_t *p,size_t n,unsigned h2e,unsigned *spp){
    unsigned found=0,ext=0;
    for(size_t i=36;i<n;){if(n-i<2||p[i+1]>n-i-2)return 0;
        unsigned len=p[i+1];
        if(p[i]==48){
            if(found++||len+2!=sizeof rsn)return 0;
            uint8_t expected[sizeof rsn];cp(expected,rsn,sizeof rsn);
            unsigned bits=(unsigned)(p[i+21]&12)<<8;
            if((bits&0x800)&&!(bits&0x400))return 0;
            expected[21]|=(uint8_t)(bits>>8);
            if(!eq(p+i,expected,sizeof expected))return 0;
            *spp=bits;
        }
        if(p[i]==244){if(ext++||!len)return 0;if(h2e&&!(p[i+2]&0x20))return 0;}
        i+=len+2;
    }
    return found==1&&(!h2e||ext==1);
}
int wifi_wpa3_station_start(wifi_wpa3_station *s,const uint8_t mac[6],const uint8_t *beacon,size_t n,unsigned h2e,const uint8_t *pw,size_t pn){
    if(!s||s->phase||!mac||!beacon||h2e>1||!unicast(mac)||!pw||!pn||pn>63)return 0;
    wifi_bss b;unsigned spp=0;
    if(!wifi_parse_beacon(beacon,n,&b)||!b.privacy||!b.sae_advertised||!b.pmf_required||!b.pmf_capable||
       !b.ssid_length||!b.channel||b.channel>14||!unicast(b.bssid)||eq(mac,b.bssid,6)||!beacon_ok(beacon,n,h2e,&spp))return 0;
    wifi_wpa3_station_clear(s);s->ap_spp=spp;s->local_spp=(spp&0x400)?0xc00:0;wifi_station *t=&s->link.data.station;
    cp(t->mac,mac,6);cp(t->ap,b.bssid,6);cp((uint8_t *)t->ssid,(const uint8_t *)b.ssid,b.ssid_length);
    t->ssid_len=b.ssid_length;t->channel=b.channel;t->secure=1;t->state=WIFI_AUTH_WAIT;
    if(!wifi_sae_auth_start(&s->auth,h2e,(const uint8_t *)t->ssid,t->ssid_len,pw,pn,t->mac,t->ap)){wifi_wpa3_station_clear(s);return 0;}
    s->phase=1;return 1;
}
size_t wifi_wpa3_station_initial(wifi_wpa3_station *s,uint8_t *out,size_t cap){
    if(!s||s->phase!=1||!out||cap<128)return 0;
    size_t n=wifi_sae_auth_initial(&s->auth,out+24,cap-24);
    if(n)header(&s->link.data.station,out,0xb0,0);return n?n+24:0;
}
static size_t assoc(wifi_wpa3_station *s,uint8_t *out,size_t cap){
    wifi_station *t=&s->link.data.station;size_t n=30+t->ssid_len+sizeof rates+sizeof rsn+(s->auth.h2e?3:0);
    if(cap<n)return 0;
    header(t,out,0,0);out[24]=0x11;out[25]=0;out[26]=10;out[27]=0;out[28]=0;out[29]=t->ssid_len;
    cp(out+30,(const uint8_t *)t->ssid,t->ssid_len);
    size_t off=30+t->ssid_len;cp(out+off,rates,sizeof rates);off+=sizeof rates;cp(out+off,rsn,sizeof rsn);out[off+21]|=(uint8_t)(s->local_spp>>8);off+=sizeof rsn;
    if(s->auth.h2e){out[off++]=244;out[off++]=1;out[off++]=0x20;}return off;
}
size_t wifi_wpa3_station_rx(wifi_wpa3_station *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!s||!in||!out||in==out||n<24||cap<128||!s->phase)return 0;
    wifi_station *t=&s->link.data.station;
    if(!eq(in+4,t->mac,6)||!eq(in+10,t->ap,6)||(in[22]&15)||(in[1]&0x84))return 0;
    if(s->phase==1&&in[0]==0xb0&&!(in[1]&0x43)&&eq(in+16,t->ap,6)){
        size_t r=wifi_sae_auth_rx(&s->auth,in+24,n-24,out+24,cap-24);
        if(r){header(t,out,0xb0,0);return r+24;}
        if(s->auth.session.state==4){r=assoc(s,out,cap);if(r){s->phase=2;t->state=WIFI_ASSOC_WAIT;}return r;}
        if(!s->auth.session.state)wifi_wpa3_station_clear(s);
        return 0;
    }
    if(s->phase==2&&in[0]==0x10&&!(in[1]&0x43)&&eq(in+16,t->ap,6)&&n>=30){
        unsigned aid=le16(in+28)&0x3fff;
        if(le16(in+26)||!aid||aid>2007||!wifi_wpa3_begin(&s->handshake,&s->auth.session)){wifi_wpa3_station_clear(s);return 0;}
        s->handshake.ap_spp=s->ap_spp;s->handshake.local_spp=s->local_spp;
        wifi_sae_auth_clear(&s->auth);t->aid=aid;t->state=WIFI_KEY_WAIT;s->phase=3;return 0;
    }
    if((s->phase==3||s->phase==4)&&in[0]==8&&(in[1]&0x47)==2&&eq(in+16,t->ap,6)&&n>=131&&cap>=159&&eq(in+24,snap,8)){
        size_t r=wifi_wpa3_step(&s->handshake,in+32,n-32,out+32,cap-32);
        if(r){header(t,out,8,1);cp(out+24,snap,8);if(s->handshake.state==3)s->phase=4;return r+32;}
    }
    return 0;
}
size_t wifi_wpa3_station_retry(wifi_wpa3_station *s,uint8_t *out,size_t cap){
    if(!s||!out||cap<128)return 0;
    size_t n=0;
    if(s->phase==1){
        n=wifi_sae_auth_retry(&s->auth,out+24,cap-24);
        if(n){header(&s->link.data.station,out,0xb0,0);n+=24;}
        else if(!s->auth.session.state)wifi_wpa3_station_clear(s);
    }else if(s->phase==2)n=assoc(s,out,cap);
    if(n)out[1]|=8;
    return n;
}
int wifi_wpa3_station_m4_sent(wifi_wpa3_station *s,int sent){
    if(!s||s->phase!=4||!sent||!wifi_wpa3_link_activate(&s->link,&s->handshake,1))return 0;
    s->phase=5;s->spp_active=!!(s->local_spp&0x400);return 1;
}

unsigned wifi_wpa3_station_spp(const wifi_wpa3_station *s){return s&&s->phase==5&&s->link.active&&s->spp_active;}
