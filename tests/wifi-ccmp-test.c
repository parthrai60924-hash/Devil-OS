#include <assert.h>
#include <string.h>
#include "wifi_link.h"
int main(void){
    wifi_link l={0};wifi_wpa2 w={0};wifi_ccmp ap={0},group={0};
    const uint8_t sta[]={2,0,0,0,0,1},bssid[]={2,0,0,0,0,2};
    memcpy(l.station.mac,sta,6);memcpy(l.station.ap,bssid,6);l.station.state=WIFI_KEY_WAIT;
    memcpy(w.sta,sta,6);memcpy(w.ap,bssid,6);w.state=3;w.gtk_index=1;
    for(unsigned i=0;i<16;i++){w.ptk[32+i]=i;w.gtk[i]=32+i;}
    assert(!wifi_link_activate(&l,&w,0,0));assert(wifi_link_activate(&l,&w,0,1));assert(!wifi_link_activate(&l,&w,0,1));
    assert(wifi_ccmp_install(&ap,w.ptk+32,0,0));assert(wifi_ccmp_install(&group,w.gtk,1,0));
    uint8_t eth[60]={0},frame[128],plain[128],received[64],down[128];
    memcpy(eth,bssid,6);memcpy(eth+6,sta,6);eth[12]=8;eth[14]=0x45;
    size_t n=wifi_link_tx(&l,eth,sizeof eth,frame,sizeof frame);assert(n==94);
    assert(wifi_ccmp_open(&ap,frame,n,plain,sizeof plain)==78);assert(!wifi_ccmp_open(&ap,frame,n,plain,sizeof plain));
    plain[1]=2;memcpy(plain+4,sta,6);memcpy(plain+10,bssid,6);memcpy(plain+16,bssid,6);
    n=wifi_ccmp_seal(&ap,plain,78,down,sizeof down);assert(n==94);
    down[n-1]^=1;assert(!wifi_link_rx(&l,down,n,received,sizeof received));down[n-1]^=1;
    assert(wifi_link_rx(&l,down,n,received,sizeof received)==60);assert(!memcmp(received,sta,6));assert(received[14]==0x45);
    assert(!wifi_link_rx(&l,down,n,received,sizeof received));assert(!wifi_ccmp_install(&ap,w.ptk+32,0,0));
    memset(plain+4,255,6);n=wifi_ccmp_seal(&group,plain,78,down,sizeof down);assert(n==94);
    assert(wifi_link_rx(&l,down,n,received,sizeof received)==60&&received[0]==255);
    wifi_link_clear(&l);assert(!wifi_link_tx(&l,eth,60,frame,sizeof frame));return 0;
}
