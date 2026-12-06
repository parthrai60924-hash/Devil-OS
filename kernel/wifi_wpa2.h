#ifndef DEVIL_WIFI_WPA2_H
#define DEVIL_WIFI_WPA2_H
#include <stddef.h>
#include <stdint.h>
/* Narrow WPA2-PSK/CCMP descriptor version 2 initial four-way exchange.
 * Caller must supply fresh CSPRNG nonce and validated AP/STA RSN IEs.
 * No radio, rekey, retransmission or key installation in this module. */
typedef struct {
    uint8_t pmk[32],ap[6],sta[6],anonce[32],snonce[32],ptk[48],gtk[16];
    uint8_t ap_rsn[64],sta_rsn[64];unsigned ap_len,sta_len,gtk_index,state;
    uint64_t replay;
} wifi_wpa2;
int wifi_wpa2_begin(wifi_wpa2 *,const uint8_t *,const uint8_t *,const uint8_t *,const uint8_t *,const uint8_t *,size_t,const uint8_t *,size_t);
size_t wifi_wpa2_step(wifi_wpa2 *,const uint8_t *,size_t,uint8_t *,size_t);
void wifi_wpa2_clear(wifi_wpa2 *);
int wifi_wpa2_begin_random(wifi_wpa2 *,const uint8_t *,const uint8_t *,const uint8_t *,const uint8_t *,size_t,const uint8_t *,size_t);
#endif
