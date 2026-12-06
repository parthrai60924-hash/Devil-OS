#ifndef DEVIL_WIFI_CCMP_H
#define DEVIL_WIFI_CCMP_H
#include <stddef.h>
#include <stdint.h>
/* Narrow non-QoS infrastructure CCMP, excluding fragmentation and A-MSDU.
 * Separate per-key packet-number state; never reset with the same key. */
typedef struct {uint8_t key[16];uint64_t tx_pn,rx_pn;unsigned index,valid;uint64_t rx_pn_tid[16];} wifi_ccmp;
int wifi_ccmp_install(wifi_ccmp *,const uint8_t *,unsigned,uint64_t);
void wifi_ccmp_clear(wifi_ccmp *);
size_t wifi_ccmp_seal(wifi_ccmp *,const uint8_t *,size_t,uint8_t *,size_t);
size_t wifi_ccmp_open(wifi_ccmp *,const uint8_t *,size_t,uint8_t *,size_t);
/* QoS data (subtype 8, 26-byte header, no A-MSDU or fragments).
 * Replay is tracked per TID; TID 0 shares rx_pn with non-QoS data. Output keeps
 * the 26-byte header with the protected bit cleared. */
size_t wifi_ccmp_open_qos(wifi_ccmp *,const uint8_t *,size_t,uint8_t *,size_t);
size_t wifi_ccmp_seal_qos(wifi_ccmp *,const uint8_t *,size_t,uint8_t *,size_t);
/* Separate management replay domain; narrow fixed-length robust frames. */
size_t wifi_ccmp_mgmt_open(wifi_ccmp *,const uint8_t *,size_t,uint8_t *,size_t);
size_t wifi_ccmp_mgmt_seal(wifi_ccmp *,const uint8_t *,size_t,uint8_t *,size_t);
/* Individually authenticated non-QoS unicast fragments; reassembly is mandatory. */
size_t wifi_ccmp_seal_fragment(wifi_ccmp *,const uint8_t *,size_t,uint8_t *,size_t);
size_t wifi_ccmp_open_fragment(wifi_ccmp *,const uint8_t *,size_t,uint8_t *,size_t);
#endif
