#include "wifi_scan.h"
/* Decode a bare 802.11 beacon/probe response, without radiotap or FCS.
 * This is a MAC-layer parser, not a radio driver. */
int wifi_parse_beacon(const uint8_t *p,size_t n,wifi_bss *out){
    if(!p||!out||n<36||(p[0]!=0x80&&p[0]!=0x50)||(p[1]&0xc3))return 0;
    wifi_bss b={0};for(unsigned i=0;i<6;i++)b.bssid[i]=p[16+i];
    b.privacy=(p[34]>>4)&1;unsigned ssid=0;
    for(size_t i=36;i<n;){
        if(n-i<2)return 0;unsigned tag=p[i],len=p[i+1];i+=2;
        if(len>n-i)return 0;
        if(tag==0){if(ssid++||len>32)return 0;b.ssid_length=len;for(unsigned j=0;j<len;j++)b.ssid[j]=(char)p[i+j];}
        else if(tag==3&&len==1)b.channel=p[i];
        else if(tag==48&&len>=2)b.rsn=1;
        i+=len;
    }
    if(!ssid)return 0;*out=b;return 1;
}
