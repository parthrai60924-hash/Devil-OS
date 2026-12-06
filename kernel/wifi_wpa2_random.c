#include "wifi_wpa2.h"
#include "wifi_crypto.h"
#include "random.h"
/* The real path obtains fresh nonce material, rather than accepting a
 * caller-generated deterministic nonce. Fail closed if entropy unavailable. */
int wifi_wpa2_begin_random(wifi_wpa2 *s,const uint8_t *pmk,const uint8_t *ap,const uint8_t *sta,
                            const uint8_t *arsn,size_t an,const uint8_t *srsn,size_t sn){
    uint8_t nonce[32];
    if(!s)return 0;
    if(!random_bytes(nonce,sizeof nonce)){wifi_wpa2_clear(s);return 0;}
    int ok=wifi_wpa2_begin(s,pmk,ap,sta,nonce,arsn,an,srsn,sn);
    wifi_secure_zero(nonce,sizeof nonce);
    if(!ok)wifi_wpa2_clear(s);
    return ok;
}
