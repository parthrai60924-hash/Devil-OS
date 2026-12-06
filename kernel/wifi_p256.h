#ifndef DEVIL_WIFI_P256_H
#define DEVIL_WIFI_P256_H
#include <stdint.h>
/* Native experimental P-256. All encodings big-endian; points are X||Y.
 * Invalid inputs and infinity return zero and wipe output. Scalar range
 * for multiplication is 1..n-1. Fixed-loop arithmetic is not a claim of
 * audited constant-time machine code. Do not use with production secrets. */
int wifi_p256_mul(const uint8_t scalar[32],const uint8_t point[64],uint8_t out[64]);
int wifi_p256_add(const uint8_t a[64],const uint8_t b[64],uint8_t out[64]);
int wifi_p256_negate(const uint8_t point[64],uint8_t out[64]);
int wifi_p256_from_x(const uint8_t x[32],unsigned odd,uint8_t out[64]);
int wifi_p256_scalar_add(const uint8_t a[32],const uint8_t b[32],uint8_t out[32]);
int wifi_p256_scalar_valid(const uint8_t s[32]);
/* SAE H2E primitives: 48-byte field reduction + SSWU, and
 * hash reduction modulo order-1 followed by adding one. */
int wifi_p256_sswu(const uint8_t [48],uint8_t [64]);
int wifi_p256_h2e_scalar(const uint8_t [32],uint8_t [32]);
#endif
