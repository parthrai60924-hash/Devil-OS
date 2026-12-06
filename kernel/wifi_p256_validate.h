#ifndef DEVIL_WIFI_P256_VALIDATE_H
#define DEVIL_WIFI_P256_VALIDATE_H
#include <stdint.h>
/* Validation of public, uncompressed P-256 SAE commit values only.
 * This does not implement secret scalar multiplication or password mapping. */
int wifi_p256_public_point_valid(const uint8_t xy[64]);
int wifi_p256_commit_scalar_valid(const uint8_t scalar[32]);
int wifi_sae19_commit_valid(const uint8_t commit[96]);
#endif
