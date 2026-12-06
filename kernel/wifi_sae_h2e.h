#ifndef DEVIL_WIFI_SAE_H2E_H
#define DEVIL_WIFI_SAE_H2E_H
#include <stddef.h>
#include <stdint.h>
/* Group 19, without password identifier. Derive PT from SSID/password,
 * then MAC-bound PWE. No protocol negotiation or real AP support. */
int wifi_sae_h2e_pt(const uint8_t *,size_t,const uint8_t *,size_t,uint8_t [64]);
int wifi_sae_h2e_pwe(const uint8_t [64],const uint8_t [6],const uint8_t [6],uint8_t [64]);
#endif
