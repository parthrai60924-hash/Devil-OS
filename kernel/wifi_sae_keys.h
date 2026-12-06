#ifndef DEVIL_WIFI_SAE_KEYS_H
#define DEVIL_WIFI_SAE_KEYS_H
#include <stdint.h>
/* Group 19 post-ECC key schedule only. Inputs MUST be supplied by a validated
 * P-256 SAE engine. This is not a password-to-element or commit implementation. */
int wifi_sae19_keys(const uint8_t shared_x[32],const uint8_t scalar_sum[32],uint8_t kck[32],uint8_t pmk[32],uint8_t pmkid[16]);
void wifi_sae19_confirm(const uint8_t kck[32],uint16_t count,const uint8_t first[96],const uint8_t second[96],uint8_t out[32]);
int wifi_sae19_check_confirm(const uint8_t kck[32],uint16_t count,const uint8_t peer[96],const uint8_t own[96],const uint8_t received[32]);
#endif
