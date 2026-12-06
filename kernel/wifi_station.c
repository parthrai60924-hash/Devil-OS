#include "wifi_station.h"
static void copy(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int same(const uint8_t *a,const uint8_t *b,unsigned n){while(n--)if(*a++!=*b++)return 0;return 1;}
static unsigned le16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static void put16(uint8_t *p,unsigned v){p[0]=v;p[1]=v>>8;}
static int unicast(const uint8_t *p){unsigned n=0;for(unsigned i=0;i<6;i++)n|=p[i];return n&&!(p[0]&1);}
static void header(wifi_station *s,uint8_t *p,unsigned fc,const uint8_t *dest){
    for(unsigned i=0;i<24;i++)p[i]=0;
    put16(p,fc);copy(p+4,s->ap,6);copy(p+10,s->mac,6);copy(p+16,dest,6);
    put16(p+22,(s->seq++&4095)<<4);
}
int wifi_station_start(wifi_station *s,const uint8_t mac[6],const wifi_bss *b,int secure){
    if(!s||!mac||!b||!unicast(mac)||!unicast(b->bssid)||!b->ssid_length||b->ssid_length>32||b->channel<1||b->channel>14)return 0;
    /* Do not downgrade a protected network or negotiate unsupported suites. */
    if(secure?(!b->privacy||!b->wpa2_psk_ccmp||b->pmf_required):(b->privacy||b->rsn))return 0;
    copy(s->mac,mac,6);copy(s->ap,b->bssid,6);
    for(unsigned i=0;i<b->ssid_length;i++)s->ssid[i]=b->ssid[i];
    s->ssid[b->ssid_length]=0;s->ssid_len=b->ssid_length;s->channel=b->channel;
    s->seq=s->aid=0;s->secure=!!secure;s->state=WIFI_AUTH_WAIT;return 1;
}
size_t wifi_station_request(wifi_station *s,uint8_t *p,size_t cap){
    if(!s||!p)return 0;
    if(s->state==WIFI_AUTH_WAIT){
        if(cap<30)return 0;header(s,p,0xb0,s->ap);put16(p+24,0);put16(p+26,1);put16(p+28,0);return 30;
    }
    if(s->state!=WIFI_ASSOC_WAIT)return 0;
    static const uint8_t rates[]={1,4,0x82,0x84,0x8b,0x96,50,4,12,24,48,108};
    static const uint8_t rsn[]={48,20,1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,2,0,0};
    size_t n=28+2+s->ssid_len+sizeof rates+(s->secure?sizeof rsn:0);
    if(cap<n)return 0;
    header(s,p,0,s->ap);put16(p+24,1|(s->secure?16:0));put16(p+26,10);
    p[28]=0;p[29]=s->ssid_len;copy(p+30,(const uint8_t *)s->ssid,s->ssid_len);
    copy(p+30+s->ssid_len,rates,sizeof rates);
    if(s->secure)copy(p+30+s->ssid_len+sizeof rates,rsn,sizeof rsn);
    return n;
}
int wifi_station_response(wifi_station *s,const uint8_t *p,size_t n){
    if(!s||!p||n<24||p[1]&0x43||!same(p+4,s->mac,6)||!same(p+10,s->ap,6)||!same(p+16,s->ap,6))return 0;
    if((p[0]==0xc0||p[0]==0xa0)&&n>=26){s->state=WIFI_FAILED;return 1;}
    if(s->state==WIFI_AUTH_WAIT&&p[0]==0xb0&&n>=30){
        if(le16(p+24)||le16(p+26)!=2)return 0;
        s->state=le16(p+28)?WIFI_FAILED:WIFI_ASSOC_WAIT;return 1;
    }
    if(s->state==WIFI_ASSOC_WAIT&&p[0]==0x10&&n>=30){
        unsigned aid=le16(p+28)&0x3fff;
        if(le16(p+26)||!aid||aid>2007){s->state=WIFI_FAILED;return 1;}
        s->aid=aid;s->state=s->secure?WIFI_KEY_WAIT:WIFI_ASSOCIATED_OPEN;return 1;
    }
    return 0;
}
/* Open-network Ethernet bridge only. Protected data must stay blocked until
 * a complete authenticated key exchange and CCMP implementation exists. */
static const uint8_t snap[]={0xaa,0xaa,3,0,0,0};
size_t wifi_station_tx(wifi_station *s,const uint8_t *eth,size_t n,uint8_t *p,size_t cap){
    if(!s||s->state!=WIFI_ASSOCIATED_OPEN||!eth||!p||n<14||n>1514||cap<n+18||!same(eth+6,s->mac,6)||eth[12]<6)return 0;
    header(s,p,0x0108,eth);copy(p+24,snap,6);copy(p+30,eth+12,n-12);return n+18;
}
size_t wifi_station_rx(const wifi_station *s,const uint8_t *p,size_t n,uint8_t *eth,size_t cap){
    if(!s||s->state!=WIFI_ASSOCIATED_OPEN||!p||!eth||n<32||n>1532||cap<n-18||p[0]!=8||(p[1]&0x47)!=2||
       (p[22]&15)||!same(p+10,s->ap,6)||(!same(p+4,s->mac,6)&&!(p[4]&1))||!same(p+24,snap,6)||p[30]<6)return 0;
    copy(eth,p+4,6);copy(eth+6,p+16,6);copy(eth+12,p+30,n-30);return n-18;
}
