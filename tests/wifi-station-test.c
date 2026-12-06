#include <assert.h>
#include <string.h>
#include "wifi_station.h"
#include "wifi_crypto.h"
int main(void){
    const uint8_t expected[32]={0xf4,0x2c,0x6f,0xc5,0x2d,0xf0,0xeb,0xef,0x9e,0xbb,0x4b,0x90,0xb3,0x8a,0x5f,0x90,0x2e,0x83,0xfe,0x1b,0x13,0x5a,0x70,0xe2,0x3a,0xed,0x76,0x2e,0x97,0x10,0xa1,0x2e};
    uint8_t pmk[32];assert(wifi_wpa2_pmk((const uint8_t *)"password",8,(const uint8_t *)"IEEE",4,pmk));
    assert(!memcmp(pmk,expected,32));assert(!wifi_wpa2_pmk((const uint8_t *)"short",5,(const uint8_t *)"IEEE",4,pmk));
    uint8_t mac[]={2,0,0,0,0,1},ap[]={2,0,0,0,0,2},peer[]={2,0,0,0,0,3};
    wifi_bss b={.ssid="TEST",.ssid_length=4,.channel=6};memcpy(b.bssid,ap,6);
    wifi_station s;uint8_t frame[1600],reply[64]={0},eth[64]={0},decoded[64];
    assert(wifi_station_start(&s,mac,&b,0)&&wifi_station_request(&s,frame,sizeof frame)==30);
    memcpy(reply+4,mac,6);memcpy(reply+10,ap,6);memcpy(reply+16,ap,6);
    reply[0]=0xb0;reply[26]=2;assert(wifi_station_response(&s,reply,30)&&s.state==WIFI_ASSOC_WAIT);
    assert(wifi_station_request(&s,frame,sizeof frame)>30);
    reply[0]=0x10;reply[26]=0;reply[28]=1;assert(wifi_station_response(&s,reply,30)&&s.state==WIFI_ASSOCIATED_OPEN);
    memcpy(eth,peer,6);memcpy(eth+6,mac,6);eth[12]=8;
    assert(wifi_station_tx(&s,eth,64,frame,sizeof frame)==82);
    frame[1]=2;memcpy(frame+4,mac,6);memcpy(frame+10,ap,6);memcpy(frame+16,peer,6);
    assert(wifi_station_rx(&s,frame,82,decoded,64)==64&&!memcmp(decoded,mac,6)&&!memcmp(decoded+6,peer,6));
    b.privacy=b.rsn=b.wpa2_psk_ccmp=1;assert(!wifi_station_start(&s,mac,&b,0));
    assert(wifi_station_start(&s,mac,&b,1));
    reply[0]=0xb0;reply[26]=2;reply[28]=0;assert(wifi_station_response(&s,reply,30));
    reply[0]=0x10;reply[26]=0;reply[28]=1;assert(wifi_station_response(&s,reply,30)&&s.state==WIFI_KEY_WAIT);
    assert(!wifi_station_tx(&s,eth,64,frame,sizeof frame));
    uint8_t eapol[99]={0},key[16]={0},digest[20];eapol[0]=2;eapol[1]=3;eapol[3]=95;eapol[4]=2;eapol[5]=1;eapol[6]=2;
    wifi_hmac_sha1(key,16,eapol,sizeof eapol,digest);memcpy(eapol+81,digest,16);
    assert(wifi_wpa2_mic_verify(key,eapol,sizeof eapol));eapol[81]^=1;assert(!wifi_wpa2_mic_verify(key,eapol,sizeof eapol));
    wifi_secure_zero(pmk,sizeof pmk);
    return 0;
}
