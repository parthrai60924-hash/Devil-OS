#ifndef DEVIL_P256_H
#define DEVIL_P256_H
#include <stdint.h>
/* Reference group arithmetic. Public inputs only: NOT constant-time.
 * SEC1 uncompressed point encoding (04 || X || Y), 32-byte big-endian scalar.
 * Returns 1 on success, 0 for invalid inputs or infinity. */
int p256_validate(const uint8_t point[65]);
int p256_mul_public(uint8_t out[65], const uint8_t scalar[32], const uint8_t point[65]);
int p256_base_mul_public(uint8_t out[65], const uint8_t scalar[32]);
#endif
