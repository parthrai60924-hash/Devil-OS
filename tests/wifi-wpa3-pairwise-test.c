#include <assert.h>
#include <string.h>
#include <openssl/evp.h>
#include "wifi_wpa3_pairwise.h"
#include "wifi_aes.h"
#include "wifi_sha256.h"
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
int main(void){
    wifi_wpa3_link l={0};wifi_wpa3 w={0};wifi_sae_session a={0};
    const uint8_t ap[]={2,0,0,0,0,2},sta[]={2,0,0,0,0,1};
    uint8_t nonce[32],p[99],f[195],out[200],first[127],key[16];
    for(unsigned i=0;i<32;i++){a.pmk[i]=i;nonce[i]=64+i;}
    memcpy(a.own_mac,sta,6);memcpy(a.peer_mac,ap,6);a.state=4;
    memcpy(l.data.station.mac,sta,6);memcpy(l.data.station.ap,ap,6);l.data.station.state=WIFI_KEY_WAIT;
    assert(wifi_wpa3_begin_nonce(&w,&a,nonce));m1(p,1,32);
    assert(wifi_wpa3_step(&w,p,99,out,200)==127);m3(f,&w,2);
    assert(wifi_wpa3_step(&w,f,195,out,200)==99&&wifi_wpa3_link_activate(&l,&w,1)&&l.pmk_valid);
    memcpy(key,l.data.pairwise.key,16);l.data.pairwise.tx_pn=9;l.data.group.rx_pn=10;l.bip.ipn=11;
    assert(wifi_wpa3_pairwise_rx(&l,f,195,out,200)==99&&l.data.pairwise.tx_pn==9);
    assert(!wifi_wpa3_pairwise_rx(&l,p,99,out,200));m1(p,3,128);
    assert(wifi_wpa3_pairwise_rx(&l,p,99,first,127)==127);
    assert(wifi_wpa3_pairwise_rx(&l,p,99,out,200)==127&&!memcmp(first,out,127));
    assert(!memcmp(key,l.data.pairwise.key,16)&&l.data.pairwise.tx_pn==9);
    m3(f,&l.pending,4);f[81]^=1;assert(!wifi_wpa3_pairwise_rx(&l,f,195,out,200));f[81]^=1;
    assert(wifi_wpa3_pairwise_rx(&l,f,195,out,200)==99);
    assert(wifi_wpa3_pairwise_rx(&l,f,195,out,200)==99);
    assert(!wifi_wpa3_pairwise_commit(&l,0)&&!memcmp(key,l.data.pairwise.key,16));
    assert(wifi_wpa3_pairwise_commit(&l,1)&&memcmp(key,l.data.pairwise.key,16)&&l.data.pairwise.tx_pn==0&&l.data.group.rx_pn==10&&l.bip.ipn==11);
    l.data.pairwise.tx_pn=8;assert(wifi_wpa3_pairwise_rx(&l,f,195,out,200)==99&&l.data.pairwise.tx_pn==8);
    assert(!wifi_wpa3_pairwise_commit(&l,1));wifi_wpa3_link_clear(&l);assert(!l.pmk_valid);return 0;
}
