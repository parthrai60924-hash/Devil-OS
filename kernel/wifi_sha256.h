#ifndef DEVIL_WIFI_SHA256_H
#define DEVIL_WIFI_SHA256_H
#include <stdint.h>
#include <stddef.h>
void wifi_hmac_sha256(const uint8_t *,size_t,const uint8_t *,size_t,uint8_t [32]);
/* IEEE 802.11 KDF: LE16 counter || label || context || LE16 output bits. */
int wifi_kdf_sha256(const uint8_t *,size_t,const uint8_t *,size_t,const uint8_t *,size_t,uint8_t *,size_t);
#endif
