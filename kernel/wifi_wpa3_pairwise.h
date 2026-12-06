#ifndef DEVIL_WIFI_WPA3_PAIRWISE_H
#define DEVIL_WIFI_WPA3_PAIRWISE_H
#include "wifi_wpa3_link.h"
/* Serialized initial-suite PTK refresh. Caller binds AP and invokes with
 * validated EAPOL frames. M4 transmission must be confirmed before commit.
 * No concurrent group rekey, extended key ID or overlapping key slots.
 * On timeout during a pending exchange, clear the connection. */
size_t wifi_wpa3_pairwise_rx(wifi_wpa3_link *,const uint8_t *,size_t,uint8_t *,size_t);
int wifi_wpa3_pairwise_commit(wifi_wpa3_link *,int m4_sent);
#endif
