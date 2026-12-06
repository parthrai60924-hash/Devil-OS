#ifndef DEVIL_WIFI_LINK_H
#define DEVIL_WIFI_LINK_H
#include "wifi_station.h"
#include "wifi_wpa2.h"
#include "wifi_ccmp.h"
#include "wifi_frag.h"
/* Caller must verify AP identity, supply fresh nonce, and confirm M4 TX.
 * Not wired to a radio. Initial association only; no rekey or roaming. */
typedef struct {wifi_station station;wifi_ccmp pairwise,group;unsigned ready;wifi_frag_rx fragments;} wifi_link;
int wifi_link_activate(wifi_link *,const wifi_wpa2 *,uint64_t group_rsc,int m4_sent);
void wifi_link_clear(wifi_link *);
size_t wifi_link_tx(wifi_link *,const uint8_t *,size_t,uint8_t *,size_t);
size_t wifi_link_rx(wifi_link *,const uint8_t *,size_t,uint8_t *,size_t);
/* Explicit QoS TX; caller must ensure peer QoS negotiation. TID 0..7. */
size_t wifi_link_tx_qos(wifi_link *,const uint8_t *,size_t,unsigned,uint8_t *,size_t);
/* Synchronous serial TX; callback must consume each frame before returning. */
int wifi_link_tx_fragments(wifi_link *,const uint8_t *,size_t,size_t,int (*)(void *,const uint8_t *,size_t),void *);
size_t wifi_link_rx_timed(wifi_link *,const uint8_t *,size_t,uint64_t,uint8_t *,size_t);
#endif
