#ifndef DEVIL_WIFI_FRAG_H
#define DEVIL_WIFI_FRAG_H
#include <stddef.h>
#include <stdint.h>
/* Non-QoS unicast infrastructure data, max 1508-byte MSDU body.
 * RX accepts only individually authenticated plaintext fragments. Caller
 * supplies authenticated PN and a unique key-generation identifier, resets
 * state on disconnect/rekey, and never mixes protected and clear frames. */
typedef struct {
    uint8_t frame[1532];
    size_t len;
    uint64_t pn,epoch,start_ms;
    unsigned next,active;
} wifi_frag_rx;
void wifi_frag_clear(wifi_frag_rx *);
unsigned wifi_frag_count(const uint8_t *,size_t,size_t body_limit);
size_t wifi_frag_make(const uint8_t *,size_t,size_t body_limit,unsigned index,uint8_t *,size_t);
size_t wifi_frag_feed(wifi_frag_rx *,const uint8_t *,size_t,uint64_t pn,uint64_t epoch,uint64_t now_ms,uint8_t *,size_t);
#endif
