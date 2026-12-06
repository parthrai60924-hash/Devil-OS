#ifndef DEVIL_WIFI_SAE_NATIVE_H
#define DEVIL_WIFI_SAE_NATIVE_H
#include "wifi_sae_session.h"
/* Experimental group-19 legacy password mapping. No runtime library.
 * Legacy and H2E group 19; no live radio integration.
 * Not reviewed for side channels; use synthetic test passwords only. */
typedef struct {uint8_t pwe[64],random[32],scalar[32];unsigned ready;} wifi_sae_native;
int wifi_sae_native_start(wifi_sae_session *,wifi_sae_native *,const uint8_t *,size_t,const uint8_t *,const uint8_t *);
int wifi_sae_native_h2e_start(wifi_sae_session *,wifi_sae_native *,const uint8_t *,size_t,const uint8_t *,size_t,const uint8_t *,const uint8_t *);
#endif
