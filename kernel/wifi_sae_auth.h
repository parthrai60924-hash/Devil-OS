#ifndef DEVIL_WIFI_SAE_AUTH_H
#define DEVIL_WIFI_SAE_AUTH_H
#include "wifi_sae_native.h"
/* Narrow station authentication body controller. Group 19 only, no rejected
 * group or password identifier extensions. Caller binds AP/STA addresses,
 * delivers validated authentication bodies and invokes retry on timeout.
 * No radio and no claim of full IEEE 802.11 interoperability. */
typedef struct {
    wifi_sae_session session;wifi_sae_native crypto;
    uint8_t cached[400],token[254];
    size_t cached_len,token_len;
    unsigned h2e,retries,challenges;
} wifi_sae_auth;
int wifi_sae_auth_start(wifi_sae_auth *,unsigned,const uint8_t *,size_t,const uint8_t *,size_t,const uint8_t *,const uint8_t *);
size_t wifi_sae_auth_initial(wifi_sae_auth *,uint8_t *,size_t);
size_t wifi_sae_auth_rx(wifi_sae_auth *,const uint8_t *,size_t,uint8_t *,size_t);
size_t wifi_sae_auth_retry(wifi_sae_auth *,uint8_t *,size_t);
void wifi_sae_auth_clear(wifi_sae_auth *);
#endif
