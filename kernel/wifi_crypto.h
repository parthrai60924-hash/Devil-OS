#ifndef DEVIL_WIFI_CRYPTO_H
#define DEVIL_WIFI_CRYPTO_H
#include <stdint.h>
#include <stddef.h>
void wifi_secure_zero(void *,size_t);
int wifi_wpa2_pmk(const uint8_t *,size_t,const uint8_t *,size_t,uint8_t out[32]);
void wifi_hmac_sha1(const uint8_t *,size_t,const uint8_t *,size_t,uint8_t out[20]);
int wifi_wpa2_ptk(const uint8_t pmk[32],const uint8_t ap[6],const uint8_t sta[6],const uint8_t anonce[32],const uint8_t snonce[32],uint8_t out[48]);
int wifi_wpa2_mic_verify(const uint8_t kck[16],const uint8_t *eapol,size_t n);
#endif
