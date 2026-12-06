#ifndef DEVIL_WIFI_AES_H
#define DEVIL_WIFI_AES_H
#include <stdint.h>
#include <stddef.h>
/* RFC 3394, AES-128 KEK, exact output length input length minus eight. */
int wifi_aes_unwrap(const uint8_t key[16],const uint8_t *,size_t,uint8_t *,size_t);
/* CCM with 13-byte nonce, 8-byte tag, disjoint input/output buffers. */
int wifi_ccm_encrypt(const uint8_t key[16],const uint8_t nonce[13],const uint8_t *,size_t,const uint8_t *,size_t,uint8_t *,uint8_t tag[8]);
int wifi_ccm_decrypt(const uint8_t key[16],const uint8_t nonce[13],const uint8_t *,size_t,const uint8_t *,size_t,const uint8_t tag[8],uint8_t *);
int wifi_aes_cmac(const uint8_t key[16],const uint8_t *,size_t,uint8_t out[16]);
#endif
