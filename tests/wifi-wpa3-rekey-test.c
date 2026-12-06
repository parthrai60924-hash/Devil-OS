#include <assert.h>
#include <string.h>
#include <openssl/evp.h>
#include "wifi_wpa3_rekey.h"
#include "wifi_aes.h"
#include "wifi_sa_query.h"
static void request(uint8_t f[163],const wifi_wpa3_link *l,unsigned replay){
    uint8_t p[56]={221,22,0,15,172,1,2,0};
    p[24]=221;p[25]=28;p[26]=0;p[27]=15;p[28]=172;p[29]=9;p[30]=5;p[32]=3;
    for(unsigned i=0;i<16;i++){p[8+i]=i+80;p[38+i]=i+100;}p[54]=221;
    memset(f,0,163);f[0]=2;f[1]=3;f[3]=159;f[4]=2;f[5]=0x13;f[6]=0x80;f[16]=replay;f[65]=2;f[98]=64;
    EVP_CIPHER_CTX *c=EVP_CIPHER_CTX_new();int a=0,b=0;
    assert(c&&EVP_EncryptInit_ex(c,EVP_aes_128_wrap(),0,l->kek,0)&&EVP_EncryptUpdate(c,f+99,&a,p,56)&&EVP_EncryptFinal_ex(c,f+99+a,&b)&&a+b==64);
    EVP_CIPHER_CTX_free(c);assert(wifi_aes_cmac(l->kck,f,163,f+81));
}
int main(void){
    wifi_wpa3_link l={0};wifi_wpa3 w={0};uint8_t ap[]={2,0,0,0,0,2},sta[]={2,0,0,0,0,1};
    memcpy(l.data.station.mac,sta,6);memcpy(l.data.station.ap,ap,6);l.data.station.state=WIFI_KEY_WAIT;
    memcpy(w.ap,ap,6);memcpy(w.sta,sta,6);w.state=3;w.gtk_id=1;w.igtk_id=4;w.replay=2;
    for(unsigned i=0;i<48;i++)w.ptk[i]=i;
    for(unsigned i=0;i<16;i++){w.gtk[i]=i+48;w.igtk[i]=i+64;}
    assert(wifi_wpa3_link_activate(&l,&w,1));
    uint8_t f[163],out[99];request(f,&l,3);
    f[81]^=1;assert(!wifi_wpa3_group_rekey(&l,f,sizeof f,out,sizeof out));f[81]^=1;
    assert(wifi_wpa3_group_rekey(&l,f,sizeof f,out,sizeof out)==99&&l.data.group.index==2&&l.bip.keyid==5);
    assert(l.data.group.rx_pn==2&&l.bip.ipn==3);
    l.data.group.rx_pn=10;l.bip.ipn=11;
    assert(wifi_wpa3_group_rekey(&l,f,sizeof f,out,sizeof out)==99&&l.data.group.rx_pn==10&&l.bip.ipn==11);
    request(f,&l,4);assert(wifi_wpa3_group_rekey(&l,f,sizeof f,out,sizeof out)==99&&l.data.group.rx_pn==10&&l.bip.ipn==11);
    request(f,&l,3);assert(!wifi_wpa3_group_rekey(&l,f,sizeof f,out,sizeof out));
    wifi_sa_query q={0};wifi_ccmp peer={0};assert(wifi_ccmp_install(&peer,l.management.key,0,0));
    uint8_t p[28]={0},enc[44],reply[44];p[0]=0xd0;memcpy(p+4,sta,6);memcpy(p+10,ap,6);memcpy(p+16,ap,6);p[24]=8;p[26]=1;p[27]=2;
    assert(wifi_ccmp_mgmt_seal(&peer,p,28,enc,44)==44);
    assert(wifi_sa_query_receive(&l,&q,enc,44,reply,44)==2);
    assert(wifi_ccmp_mgmt_open(&peer,reply,44,p,28)==28&&p[25]==1&&p[26]==1&&p[27]==2);
    assert(!wifi_sa_query_receive(&l,&q,enc,44,reply,44));
    q.active=1;q.id[0]=7;q.id[1]=8;
    assert(wifi_sa_query_request(&l,&q,reply,44)==44);
    p[0]=0xd0;memcpy(p+4,sta,6);memcpy(p+10,ap,6);memcpy(p+16,ap,6);p[24]=8;p[25]=1;p[26]=7;p[27]=8;
    assert(wifi_ccmp_mgmt_seal(&peer,p,28,enc,44)==44&&wifi_sa_query_receive(&l,&q,enc,44,reply,44)==1&&!q.active);
    wifi_wpa3_link_clear(&l);return 0;
}
