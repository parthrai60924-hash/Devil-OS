#include <assert.h>
#include <string.h>
#include "wifi_wpa3_link.h"
#include "wifi_aes.h"
int main(void){
    wifi_wpa3_link l={0};wifi_wpa3 w={0};uint8_t ap[]={2,0,0,0,0,2},sta[]={2,0,0,0,0,1};
    memcpy(l.data.station.mac,sta,6);memcpy(l.data.station.ap,ap,6);l.data.station.state=WIFI_KEY_WAIT;
    memcpy(w.ap,ap,6);memcpy(w.sta,sta,6);w.state=3;w.gtk_id=1;w.igtk_id=4;
    for(unsigned i=0;i<16;i++){w.ptk[32+i]=i;w.gtk[i]=i+16;w.igtk[i]=i+32;}
    assert(!wifi_wpa3_link_activate(&l,&w,0)&&!l.data.ready);
    assert(wifi_wpa3_link_activate(&l,&w,1)&&l.active&&l.data.ready&&!w.state);
    assert(!wifi_wpa3_link_activate(&l,&w,1));
    uint8_t eth[60]={0},packet[128];memcpy(eth+6,sta,6);eth[12]=8;
    assert(wifi_link_tx(&l.data,eth,sizeof eth,packet,sizeof packet)==94);
    uint8_t f[42]={0},aad[22]={0},nonce[13]={0},body[2]={3,0};
    f[0]=0xc0;memcpy(f+4,sta,6);memcpy(f+10,ap,6);memcpy(f+16,ap,6);
    assert(!wifi_wpa3_link_management(&l,f,26)&&l.active);
    f[1]=0x40;f[24]=1;f[27]=0x20;aad[0]=0xc0;aad[1]=0x40;
    memcpy(aad+2,f+4,18);nonce[0]=0x10;memcpy(nonce+1,ap,6);nonce[12]=1;
    assert(wifi_ccm_encrypt(l.management.key,nonce,aad,22,body,2,f+32,f+34));
    f[34]^=1;assert(!wifi_wpa3_link_management(&l,f,42)&&l.active);f[34]^=1;
    assert(wifi_wpa3_link_management(&l,f,42)&&!l.active&&!l.data.ready);
    assert(!wifi_wpa3_link_management(&l,f,42));return 0;
}
