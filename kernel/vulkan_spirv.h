#ifndef DEVIL_VULKAN_SPIRV_H
#define DEVIL_VULKAN_SPIRV_H
#include <stddef.h>
#include <stdint.h>

/* Structural preflight only, not SPIR-V semantic or Vulkan validation.
 * Input must be aligned, readable native-endian words. Supports headers
 * for SPIR-V 1.0 through 1.6; device-specific limits are separate. */
static inline int devil_spirv_preflight(const uint32_t *words, size_t count)
{
    if (!words || count < 6 || words[0] != UINT32_C(0x07230203))
        return 0;
    uint32_t version = words[1];
    if ((version & UINT32_C(0xff0000ff)) ||
        ((version >> 16) & 255u) != 1u ||
        ((version >> 8) & 255u) > 6u ||
        words[3] == 0 || words[3] > UINT32_C(0x003fffff) ||
        words[4] != 0)
        return 0;
    size_t pos = 5;
    while (pos < count) {
        size_t length = words[pos] >> 16;
        if (!length || length > count - pos)
            return 0;
        pos += length;
    }
    return 1;
}
#endif
