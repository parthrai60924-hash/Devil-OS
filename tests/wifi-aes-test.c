#include <assert.h>
#include <string.h>
#include "wifi_aes.h"
int main(void){
    const uint8_t kek[16]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    uint8_t wrapped[24]={0x1f,0xa6,0x8b,0x0a,0x81,0x12,0xb4,0x47,0xae,0xf3,0x4b,0xd8,0xfb,0x5a,0x7b,0x82,0x9d,0x3e,0x86,0x23,0x71,0xd2,0xcf,0xe5},out[64];
    assert(wifi_aes_unwrap(kek,wrapped,24,out,sizeof out));for(unsigned i=0;i<16;i++)assert(out[i]==i*17);
    wrapped[0]^=1;assert(!wifi_aes_unwrap(kek,wrapped,24,out,sizeof out));for(unsigned i=0;i<16;i++)assert(!out[i]);
    uint8_t key[16],aad[8],plain[23],cipher[23],tag[8],nonce[13]={0,0,0,3,2,1,0,0xa0,0xa1,0xa2,0xa3,0xa4,0xa5};
    const uint8_t expected[31]={0x58,0x8c,0x97,0x9a,0x61,0xc6,0x63,0xd2,0xf0,0x66,0xd0,0xc2,0xc0,0xf9,0x89,0x80,0x6d,0x5f,0x6b,0x61,0xda,0xc3,0x84,0x17,0xe8,0xd1,0x2c,0xfd,0xf9,0x26,0xe0};
    for(unsigned i=0;i<16;i++)key[i]=0xc0+i;
    for(unsigned i=0;i<8;i++)aad[i]=i;
    for(unsigned i=0;i<23;i++)plain[i]=8+i;
    assert(wifi_ccm_encrypt(key,nonce,aad,8,plain,23,cipher,tag));assert(!memcmp(cipher,expected,23)&&!memcmp(tag,expected+23,8));
    assert(wifi_ccm_decrypt(key,nonce,aad,8,cipher,23,tag,out));assert(!memcmp(out,plain,23));
    tag[0]^=1;assert(!wifi_ccm_decrypt(key,nonce,aad,8,cipher,23,tag,out));for(unsigned i=0;i<23;i++)assert(!out[i]);
    return 0;
}
