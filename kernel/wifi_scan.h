#ifndef DEVIL_WIFI_SCAN_H
#define DEVIL_WIFI_SCAN_H
#include <stddef.h>
#include <stdint.h>
typedef struct {uint8_t bssid[6];char ssid[33];unsigned ssid_length,channel,privacy,rsn,wpa2_psk_ccmp,pmf_required,pmf_capable,sae_advertised;} wifi_bss;
int wifi_parse_beacon(const uint8_t *,size_t,wifi_bss *);
#endif
