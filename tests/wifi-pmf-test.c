#include <assert.h>
#include <string.h>
#include "wifi_pmf.h"
#include "wifi_aes.h"
int main(void){
    wifi_bip b={0};uint8_t key[16],ap[]={2,0,0,0,0,1};
    for(unsigned i=0;i<16;i++)key[i]=i;
    uint8_t frame[44]={0},input[40]={0},tag[16];
    frame[0]=0xc0;memset(frame+4,255,6);memcpy(frame+10,ap,6);memcpy(frame+16,ap,6);
    frame[24]=3;frame[26]=76;frame[27]=16;frame[28]=4;frame[30]=1;
    input[0]=0xc0;memcpy(input+2,frame+4,18);memcpy(input+20,frame+24,20);
    assert(wifi_aes_cmac(key,input,40,tag));memcpy(frame+36,tag,8);
    assert(wifi_bip_install(&b,key,4,0));
    frame[36]^=1;assert(!wifi_bip_verify(&b,frame,sizeof frame,ap)&&b.ipn==0);frame[36]^=1;
    assert(wifi_bip_verify(&b,frame,sizeof frame,ap)&&b.ipn==1);
    assert(!wifi_bip_verify(&b,frame,sizeof frame,ap));
    assert(!wifi_bip_install(&b,key,4,0));wifi_bip_clear(&b);assert(!wifi_bip_verify(&b,frame,sizeof frame,ap));return 0;
}
