#ifndef DEVIL_WIFI_WPA3_STATION_H
#define DEVIL_WIFI_WPA3_STATION_H
#include "wifi_sae_auth.h"
#include "wifi_wpa3_link.h"
/* Caller-driven single BSS WPA3-only MAC controller; bare frames, no FCS.
 * Narrow CCMP/SAE/BIP-CMAC suite, fixed 2.4GHz rates. No real radio transport.
 * All outgoing frames must be transmitted by the caller. Confirm M4 only
 * after successful TX; on transport failure clear or retry as appropriate. */
typedef struct {
    wifi_sae_auth auth;wifi_wpa3 handshake;wifi_wpa3_link link;
    unsigned phase,ap_spp,local_spp,spp_active;
} wifi_wpa3_station;
int wifi_wpa3_station_start(wifi_wpa3_station *,const uint8_t [6],const uint8_t *,size_t,unsigned,const uint8_t *,size_t);
size_t wifi_wpa3_station_initial(wifi_wpa3_station *,uint8_t *,size_t);
size_t wifi_wpa3_station_rx(wifi_wpa3_station *,const uint8_t *,size_t,uint8_t *,size_t);
/* Timeout retransmission of the last SAE or association request (Retry bit
 * set, new sequence number). Returns 0 when retries are exhausted; SAE
 * exhaustion clears the station. */
size_t wifi_wpa3_station_retry(wifi_wpa3_station *,uint8_t *,size_t);
int wifi_wpa3_station_m4_sent(wifi_wpa3_station *,int);
/* True only after authenticated M3 and successful M4/key activation. */
unsigned wifi_wpa3_station_spp(const wifi_wpa3_station *);
void wifi_wpa3_station_clear(wifi_wpa3_station *);
#endif
