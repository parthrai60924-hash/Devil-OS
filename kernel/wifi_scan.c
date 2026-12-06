#include "wifi_scan.h"
/* Decode a bare 802.11 beacon/probe response, without radiotap or FCS.
 * This is a MAC-layer parser, not a radio driver. */
static unsigned le16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static int suite(const uint8_t *p,unsigned type){return p[0]==0&&p[1]==15&&p[2]==172&&p[3]==type;}
static int parse_rsn(const uint8_t *p,size_t n,wifi_bss *b){
    if(n<8||le16(p)!=1)return 0;
    unsigned group=suite(p+2,4),pairs=le16(p+6),ccmp=0,psk=0;
    p+=8;n-=8;
    if(!pairs||pairs>n/4)return 0;
    while(pairs--){ccmp|=suite(p,4);p+=4;n-=4;}
    if(n<2)return 0;
    unsigned akms=le16(p);p+=2;n-=2;
    if(!akms||akms>n/4)return 0;
    while(akms--){psk|=suite(p,2);b->sae_advertised|=suite(p,8);p+=4;n-=4;}
    if(n==1)return 0;
    if(n>=2){b->pmf_required=(le16(p)>>6)&1;b->pmf_capable=(le16(p)>>7)&1;p+=2;n-=2;}
    if(n){
        if(n<2)return 0;
        unsigned pmkids=le16(p);p+=2;n-=2;
        if(pmkids>n/16)return 0;
        p+=16*pmkids;n-=16*pmkids;
        if(n!=0&&n!=4)return 0;
    }
    b->wpa2_psk_ccmp=group&&ccmp&&psk;return 1;
}
int wifi_parse_beacon(const uint8_t *p,size_t n,wifi_bss *out){
    if(!p||!out||n<36||(p[0]!=0x80&&p[0]!=0x50)||(p[1]&0xc3))return 0;
    wifi_bss b={0};for(unsigned i=0;i<6;i++)b.bssid[i]=p[16+i];
    b.privacy=(p[34]>>4)&1;unsigned ssid=0;
    for(size_t i=36;i<n;){
        if(n-i<2)return 0;unsigned tag=p[i],len=p[i+1];i+=2;
        if(len>n-i)return 0;
        if(tag==0){if(ssid++||len>32)return 0;b.ssid_length=len;for(unsigned j=0;j<len;j++)b.ssid[j]=(char)p[i+j];}
        else if(tag==3&&len==1)b.channel=p[i];
        else if(tag==48){if(b.rsn||!parse_rsn(p+i,len,&b))return 0;b.rsn=1;}
        i+=len;
    }
    if(!ssid)return 0;*out=b;return 1;
}
