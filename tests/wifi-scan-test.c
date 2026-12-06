#include <assert.h>
#include "wifi_scan.h"
int main(void){
    uint8_t frame[46]={0x80};frame[16]=2;frame[34]=0x10;
    frame[36]=0;frame[37]=3;frame[38]='A';frame[39]='P';frame[40]='1';
    frame[41]=3;frame[42]=1;frame[43]=6;
    wifi_bss b;
    assert(wifi_parse_beacon(frame,44,&b)&&b.channel==6&&b.ssid_length==3&&b.privacy&&b.bssid[0]==2);
    assert(!wifi_parse_beacon(frame,43,&b));frame[37]=33;
    assert(!wifi_parse_beacon(frame,44,&b));return 0;
}
