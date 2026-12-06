#include <assert.h>
#include <string.h>
#include "wifi_amsdu_crypto.h"
#include "wifi_aes.h"
int main(void){
    wifi_link tx={0},rx={0};uint8_t key[16]={1};
    uint8_t a[6]={2,1,2,3,4,5},b[6]={4,1,2,3,4,5};
    memcpy(tx.station.mac,a,6);memcpy(tx.station.ap,b,6);
    memcpy(rx.station.mac,b,6);memcpy(rx.station.ap,a,6);
    tx.ready=rx.ready=1;tx.station.state=rx.station.state=WIFI_KEY_WAIT;
    assert(wifi_ccmp_install(&tx.pairwise,key,0,0));
    assert(wifi_ccmp_install(&rx.pairwise,key,0,0));
    uint8_t eth[64]={0},buf[256],plain[256],out[64];
    memcpy(eth,b,6);memcpy(eth+6,a,6);eth[12]=8;eth[14]=123;
    wifi_amsdu_frame frames[2]={{eth,sizeof eth},{eth,sizeof eth}};
    assert(!wifi_amsdu_encrypt(&tx,0,200,3,frames,2,buf,sizeof buf));
    size_t n=wifi_amsdu_encrypt(&tx,1,200,3,frames,2,buf,sizeof buf);
    assert(n==186&&tx.pairwise.tx_pn==1);
    /* The TX API emits ToDS; generate the AP-to-station fixture by using
     * the actual CCM primitive with FromDS authenticated header. */
    buf[1]=0x42;
    uint8_t aad[24]={0},nonce[13]={0},body[200];
    size_t m=wifi_amsdu_pack(frames,2,body,sizeof body);assert(m==144);
    aad[0]=0x88;aad[1]=0x42;memcpy(aad+2,buf+4,18);aad[22]=0x83;
    nonce[0]=3;memcpy(nonce+1,a,6);nonce[12]=1;
    assert(wifi_ccm_encrypt(key,nonce,aad,24,body,m,buf+34,buf+34+m));
    unsigned count=0;
    buf[n-1]^=1;assert(!wifi_amsdu_decrypt(&rx,1,200,buf,n,plain,sizeof plain,&count));
    buf[n-1]^=1;assert(!wifi_amsdu_decrypt(&rx,0,200,buf,n,plain,sizeof plain,&count));
    buf[24]^=0x80;assert(!wifi_amsdu_decrypt(&rx,1,200,buf,n,plain,sizeof plain,&count));
    buf[24]^=0x80;
    assert(wifi_amsdu_decrypt(&rx,1,200,buf,n,plain,sizeof plain,&count)==m&&count==2);
    assert(wifi_amsdu_unpack(plain,m,1,out,sizeof out)==sizeof eth&&!memcmp(out,eth,sizeof eth));
    assert(!wifi_amsdu_decrypt(&rx,1,200,buf,n,plain,sizeof plain,&count));
    return 0;
}
