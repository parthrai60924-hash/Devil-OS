#ifndef DEVIL_WIFI_AMSDU_H
#define DEVIL_WIFI_AMSDU_H
#include <stddef.h>
#include <stdint.h>
/* Plaintext A-MSDU codec. Invoke only after authenticated decryption and
 * negotiated aggregation. Does not change CCMP acceptance rules. */
typedef struct {const uint8_t *frame;size_t len;} wifi_amsdu_frame;
size_t wifi_amsdu_pack(const wifi_amsdu_frame *,unsigned,uint8_t *,size_t);
/* Validate entire aggregate before delivering any frame. */
int wifi_amsdu_validate(const uint8_t *,size_t,unsigned *);
size_t wifi_amsdu_unpack(const uint8_t *,size_t,unsigned,uint8_t *,size_t);
#endif
