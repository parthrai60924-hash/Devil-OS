#ifndef DEVIL_WIFI_SHA256_H
#define DEVIL_WIFI_SHA256_H
#include <stdint.h>
#include <stddef.h>
void wifi_sha256(const uint8_t *,size_t,uint8_t [32]);
void wifi_hmac_sha256(const uint8_t *,size_t,const uint8_t *,size_t,uint8_t [32]);
/* IEEE 802.11 KDF: LE16 counter || label || context || LE16 output bits. */
int wifi_kdf_sha256(const uint8_t *,size_t,const uint8_t *,size_t,const uint8_t *,size_t,uint8_t *,size_t);
/* IEEE 802.11r SHA-256 suite: 32-byte XXKey/PMK, 16-byte key names.
 * Output buffers must not overlap input buffers or one another.
 * MDID is the two octets in wire order; R0KH-ID is 1..48 octets. */
int wifi_ft_pmk_r0(const uint8_t xxkey[32],const uint8_t *ssid,size_t ssid_len,
    const uint8_t mdid[2],const uint8_t *r0kh,size_t r0kh_len,
    const uint8_t s0kh[6],uint8_t pmk[32],uint8_t name[16]);
int wifi_ft_pmk_r1(const uint8_t r0[32],const uint8_t r0name[16],
    const uint8_t r1kh[6],const uint8_t s1kh[6],uint8_t pmk[32],uint8_t name[16]);
#endif
