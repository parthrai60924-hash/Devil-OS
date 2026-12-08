#ifndef DEVIL_NVIDIA_FW_AUTH_H
#define DEVIL_NVIDIA_FW_AUTH_H
#include <stddef.h>
#include <stdint.h>
/* Firmware authentication by pinned length and SHA-256 digest. The pin table
 * must come from the authenticated build (see scripts/fetch-nvidia-firmware.py
 * manifest). This proves the image is byte-identical to the pinned release;
 * it is NOT NVIDIA signature verification, which the hardware performs when
 * the secure booter runs. No GPU access happens here. */
typedef struct {
    const char *name;
    uint32_t bytes;
    uint8_t sha256[32];
} nvidia_fw_pin;
/* Returns 1 only if length and digest both match. Constant-time compare. */
int nvidia_fw_authenticate(const nvidia_fw_pin *pin,const uint8_t *image,size_t bytes);
/* All-or-nothing: every image must match its pin, otherwise returns 0. */
int nvidia_fw_authenticate_set(const nvidia_fw_pin *pins,const uint8_t *const *images,
    const size_t *sizes,unsigned count);
#endif
