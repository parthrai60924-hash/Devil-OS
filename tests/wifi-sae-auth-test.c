#include <assert.h>
#include <string.h>
#include "wifi_sae_auth.h"
#include <openssl/rand.h>
int random_bytes(void *p,size_t n){return RAND_bytes(p,(int)n)==1;}
static void exchange(unsigned h2e){
    wifi_sae_auth a={0},b={0};uint8_t x[400],y[400],c[400],d[400],ka[32],kb[32],ia[16],ib[16];
    const uint8_t ma[]={2,0,0,0,0,1},mb[]={2,0,0,0,0,2},ssid[]="DEVIL-TEST",pw[]="test-password";
    assert(wifi_sae_auth_start(&a,h2e,ssid,sizeof ssid-1,pw,sizeof pw-1,ma,mb));
    assert(wifi_sae_auth_start(&b,h2e,ssid,sizeof ssid-1,pw,sizeof pw-1,mb,ma));
    assert(wifi_sae_auth_initial(&a,x,sizeof x)==104&&wifi_sae_auth_initial(&b,y,sizeof y)==104);
    assert(x[4]==(h2e?126:0)&&wifi_sae_auth_retry(&a,c,sizeof c)==104&&!memcmp(x,c,104));
    uint8_t token[]={3,0,1,0,76,0,19,0,255,3,93,0x42,0x43};
    if(h2e){assert(wifi_sae_auth_rx(&a,token,sizeof token,c,sizeof c)==109&&!memcmp(c,x,104));}
    else{token[8]=0x42;token[9]=0x43;assert(wifi_sae_auth_rx(&a,token,10,c,sizeof c)==106&&!memcmp(c,x,8)&&!memcmp(c+10,x+8,96));}
    /* Token is AP-specific; peer fixture consumes the original body. */
    assert(wifi_sae_auth_rx(&a,y,104,c,sizeof c)==40&&wifi_sae_auth_rx(&b,x,104,d,sizeof d)==40);
    uint8_t retry[400];assert(wifi_sae_auth_rx(&a,y,104,retry,sizeof retry)==40&&!memcmp(retry,c,40));
    assert(!wifi_sae_auth_rx(&a,d,40,retry,sizeof retry)&&a.session.state==4);
    assert(!wifi_sae_auth_rx(&b,c,40,retry,sizeof retry)&&b.session.state==4);
    assert(wifi_sae_export(&a.session,ka,ia)&&wifi_sae_export(&b.session,kb,ib)&&!memcmp(ka,kb,32)&&!memcmp(ia,ib,16));
    wifi_sae_auth_clear(&a);wifi_sae_auth_clear(&b);
}
int main(void){exchange(0);exchange(1);return 0;}
