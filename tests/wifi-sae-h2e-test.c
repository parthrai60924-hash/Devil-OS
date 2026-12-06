#include <assert.h>
#include <string.h>
#include "wifi_sae_h2e.h"
#include "wifi_p256.h"
#include "wifi_p256_validate.h"
int main(void){
    uint8_t u[48]={0},pt[64],a[64],b[64],c[64],s[32]={0};
    assert(wifi_p256_sswu(u,a)&&wifi_p256_public_point_valid(a));
    for(unsigned i=0;i<48;i++)u[i]=255;
    assert(wifi_p256_sswu(u,b)&&wifi_p256_public_point_valid(b)&&memcmp(a,b,64));
    assert(wifi_p256_h2e_scalar(s,s)&&s[31]==1);
    const uint8_t mac1[]={2,0,0,0,0,1},mac2[]={2,0,0,0,0,2},mac3[]={2,0,0,0,0,3};
    const uint8_t ssid[]="DEVIL-TEST",pw[]="synthetic-password";
    assert(wifi_sae_h2e_pt(ssid,sizeof ssid-1,pw,sizeof pw-1,pt)&&wifi_p256_public_point_valid(pt));
    assert(wifi_sae_h2e_pwe(pt,mac1,mac2,a)&&wifi_sae_h2e_pwe(pt,mac2,mac1,b)&&!memcmp(a,b,64));
    assert(wifi_sae_h2e_pwe(pt,mac1,mac3,c)&&memcmp(a,c,64));
    assert(!wifi_sae_h2e_pwe(pt,mac1,mac1,c));
    assert(wifi_sae_h2e_pt(ssid,sizeof ssid-1,(const uint8_t *)"different",9,b)&&memcmp(pt,b,64));
    return 0;
}
