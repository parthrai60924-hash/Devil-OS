#ifndef DEVIL_WIFI_AMSDU_CRYPTO_H
#define DEVIL_WIFI_AMSDU_CRYPTO_H
#include "wifi_amsdu.h"
#include "wifi_link.h"
/* SPP A-MSDU only: caller must establish mutual SPP capability through
 * authenticated association and supply the negotiated aggregate size.
 * No fallback to unauthenticated A-MSDU flag. Legacy QoS path stays unchanged.
 * Serialized calls; use the live pairwise CCMP state, never a copy. */
size_t wifi_amsdu_encrypt(wifi_link *,unsigned spp,size_t max_body,
    unsigned tid,const wifi_amsdu_frame *,unsigned,uint8_t *,size_t);
size_t wifi_amsdu_decrypt(wifi_link *,unsigned spp,size_t max_body,
    const uint8_t *,size_t,uint8_t *,size_t,unsigned *);
#endif
