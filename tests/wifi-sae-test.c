#include <assert.h>
#include <string.h>
#include "wifi_sha256.h"
#include "wifi_sae_keys.h"
#include "wifi_aes.h"
int main(void){
    uint8_t key[20],out[32];
    memset(key,0x0b,sizeof key);
    const uint8_t expected[]={0xb0,0x34,0x4c,0x61,0xd8,0xdb,0x38,0x53,0x5c,0xa8,0xaf,0xce,0xaf,0x0b,0xf1,0x2b,0x88,0x1d,0xc2,0x00,0xc9,0x83,0x3d,0xa7,0x26,0xe9,0x37,0x6c,0x2e,0x32,0xcf,0xf7};
    wifi_hmac_sha256(key,20,(const uint8_t *)"Hi There",8,out);assert(!memcmp(out,expected,32));
    const uint8_t aeskey[]={0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
    const uint8_t tag[]={0xbb,0x1d,0x69,0x29,0xe9,0x59,0x37,0x28,0x7f,0xa3,0x7d,0x12,0x9b,0x75,0x67,0x46};
    assert(wifi_aes_cmac(aeskey,0,0,out)&&!memcmp(out,tag,16));
    uint8_t x[32],sum[32],kck[32],pmk[32],id[16],own[96],peer[96];
    for(unsigned i=0;i<32;i++){x[i]=i;sum[i]=32+i;}
    for(unsigned i=0;i<96;i++){own[i]=i;peer[i]=i+96;}
    assert(wifi_sae19_keys(x,sum,kck,pmk,id)&&!memcmp(id,sum,16));
    wifi_sae19_confirm(kck,1,peer,own,out);
    assert(wifi_sae19_check_confirm(kck,1,peer,own,out));
    assert(!wifi_sae19_check_confirm(kck,2,peer,own,out));
    assert(!wifi_sae19_check_confirm(kck,1,own,peer,out));
    out[0]^=1;assert(!wifi_sae19_check_confirm(kck,1,peer,own,out));
    return 0;
}
