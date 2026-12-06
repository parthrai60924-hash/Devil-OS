#include <assert.h>
#include <string.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include "wifi_wpa3_station.h"
#include "wifi_aes.h"
#include "wifi_sha256.h"
int random_bytes(void *p,size_t n){return RAND_bytes(p,(int)n)==1;}
static void m1(uint8_t p[99],unsigned counter,unsigned seed){
    memset(p,0,99);p[0]=2;p[1]=3;p[3]=95;p[4]=2;p[6]=0x88;p[8]=16;p[16]=counter;
    for(unsigned i=0;i<32;i++)p[17+i]=seed+i;
}
static void m3(uint8_t f[195],const wifi_wpa3 *w,unsigned counter){
    const uint8_t rsn[]={48,26,1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,8,192,0,0,0,0,15,172,6};
    uint8_t p[88]={0};memcpy(p,rsn,28);p[28]=221;p[29]=22;p[31]=15;p[32]=172;p[33]=1;p[34]=1;
    p[52]=221;p[53]=28;p[55]=15;p[56]=172;p[57]=9;p[58]=4;p[60]=1;
    for(unsigned i=0;i<16;i++){p[36+i]=96+i;p[66+i]=112+i;}p[82]=221;
    memset(f,0,195);f[0]=2;f[1]=3;f[3]=191;f[4]=2;f[5]=0x13;f[6]=0xc8;f[8]=16;f[16]=counter;memcpy(f+17,w->anonce,32);f[98]=96;
    EVP_CIPHER_CTX *c=EVP_CIPHER_CTX_new();int a=0,b=0;assert(c&&EVP_EncryptInit_ex(c,EVP_aes_128_wrap(),0,w->ptk+16,0)&&EVP_EncryptUpdate(c,f+99,&a,p,88)&&EVP_EncryptFinal_ex(c,f+99+a,&b)&&a+b==96);
    EVP_CIPHER_CTX_free(c);assert(wifi_aes_cmac(w->ptk,f,195,f+81));
}

static void frame(uint8_t *p,unsigned type,unsigned ds,const uint8_t *sta,const uint8_t *ap){
    memset(p,0,24);p[0]=type;p[1]=ds;memcpy(p+4,sta,6);memcpy(p+10,ap,6);memcpy(p+16,ap,6);
}
int main(void){
    wifi_wpa3_station s={0};wifi_sae_auth peer={0};
    uint8_t sta[]={2,0,0,0,0,1},ap[]={2,0,0,0,0,2},beacon[80]={0},out[800],in[800],reply[400],confirm[400],pmk[32],id[16];
    const uint8_t pw[]="test-password",ssid[]="TEST",rsn[]={48,26,1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,8,192,0,0,0,0,15,172,6};
    beacon[0]=0x80;memcpy(beacon+16,ap,6);beacon[34]=16;beacon[36]=0;beacon[37]=4;memcpy(beacon+38,ssid,4);
    beacon[42]=3;beacon[43]=1;beacon[44]=1;memcpy(beacon+45,rsn,28);beacon[73]=244;beacon[74]=1;beacon[75]=0x20;
    assert(wifi_wpa3_station_start(&s,sta,beacon,76,1,pw,sizeof pw-1));
    assert(wifi_sae_auth_start(&peer,1,ssid,4,pw,sizeof pw-1,ap,sta));
    assert(wifi_wpa3_station_initial(&s,out,sizeof out)==128);
    frame(in,0xb0,0,sta,ap);assert(wifi_sae_auth_initial(&peer,in+24,sizeof in-24)==104);
    assert(wifi_sae_auth_rx(&peer,out+24,104,confirm,sizeof confirm)==40);
    assert(wifi_wpa3_station_rx(&s,in,128,out,sizeof out)==64);
    assert(!wifi_sae_auth_rx(&peer,out+24,40,reply,sizeof reply)&&peer.session.state==4);
    assert(wifi_sae_export(&peer.session,pmk,id));
    memcpy(in+24,confirm,40);assert(wifi_wpa3_station_rx(&s,in,64,out,sizeof out)>0&&s.phase==2&&out[0]==0);
    frame(in,0x10,0,sta,ap);memset(in+24,0,6);in[28]=1;in[29]=0xc0;
    assert(!wifi_wpa3_station_rx(&s,in,30,out,sizeof out)&&s.phase==3&&!memcmp(pmk,s.handshake.pmk,32));
    const uint8_t snap[]={0xaa,0xaa,3,0,0,0,0x88,0x8e};
    frame(in,8,2,sta,ap);memcpy(in+24,snap,8);m1(in+32,1,32);
    assert(wifi_wpa3_station_rx(&s,in,131,out,sizeof out)==159);
    m3(in+32,&s.handshake,2);assert(wifi_wpa3_station_rx(&s,in,227,out,sizeof out)==131&&s.phase==4&&!s.link.active);
    assert(!wifi_wpa3_station_m4_sent(&s,0)&&wifi_wpa3_station_m4_sent(&s,1)&&s.phase==5&&s.link.active);
    wifi_wpa3_station_clear(&s);wifi_sae_auth_clear(&peer);return 0;
}
