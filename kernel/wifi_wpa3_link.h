#ifndef DEVIL_WIFI_WPA3_LINK_H
#define DEVIL_WIFI_WPA3_LINK_H
#include "wifi_wpa3.h"
#include "wifi_link.h"
typedef struct {wifi_link data;wifi_ccmp management;wifi_bip bip;uint8_t kck[16],kek[16],last_group_mic[16],pmk[32],pmkid[16],last_pairwise_mic[16],previous_snonce[32];wifi_wpa3 pending;
    unsigned ap_spp,local_spp;uint64_t rekey_replay;unsigned active,group_seen,pmk_valid,pairwise_seen;} wifi_wpa3_link;
/* Requires successful SAE and association, and confirmed M4 transmission.
 * No physical transport or automatic connection is enabled. */
int wifi_wpa3_link_activate(wifi_wpa3_link *,wifi_wpa3 *,int);
void wifi_wpa3_link_clear(wifi_wpa3_link *);
int wifi_wpa3_link_management(wifi_wpa3_link *,const uint8_t *,size_t);
#endif
