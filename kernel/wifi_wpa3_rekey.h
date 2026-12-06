#ifndef DEVIL_WIFI_WPA3_REKEY_H
#define DEVIL_WIFI_WPA3_REKEY_H
#include "wifi_wpa3_link.h"
/* Narrow group EAPOL 1/2 -> 2/2 with authenticated GTK and IGTK rotation.
 * Caller must bind AP address and send response. No PTK rekey or overlapping
 * receive keys. Retransmission of the last exact authenticated request is
 * acknowledged without reinstalling keys or resetting replay counters. */
size_t wifi_wpa3_group_rekey(wifi_wpa3_link *,const uint8_t *,size_t,uint8_t *,size_t);
#endif
