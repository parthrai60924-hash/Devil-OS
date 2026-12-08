#ifndef DEVIL_AMD_NAVI10_UCODE_H
#define DEVIL_AMD_NAVI10_UCODE_H
#include <stddef.h>
#include <stdint.h>
enum { AMD_UCODE_PFP, AMD_UCODE_ME, AMD_UCODE_CE, AMD_UCODE_COUNT };
typedef struct {
    const uint8_t *blob;
    size_t blob_bytes;
    uint8_t *pinned_cpu;
    size_t pinned_bytes;
    uint64_t gpu_va;
} amd_navi10_ucode_image;
typedef struct {
    volatile uint32_t *bar5;
    size_t bar_bytes;
    void *ctx;
    /* Owner must verify exclusive access, initialized GPUVM VMID0,
     * direct-load policy (not PSP), power and pinned nonoverlapping buffers. */
    int (*authorize)(void *);
    int (*verify)(void *, unsigned, const uint8_t *, size_t);
    int (*sync)(void *, unsigned, const amd_navi10_ucode_image *);
    void (*delay_us)(void *, unsigned);
    /* Optional mock hooks; real path uses bounded volatile BAR5 accesses. */
    uint32_t (*read)(void *, uint32_t);
    void (*write)(void *, uint32_t, uint32_t);
} amd_navi10_ucode_io;
/* 1 staged and programmed (CP remains halted), 0 preflight refused,
 * -1 programming failed; retain all buffers and recover/reset device.
 * Caller must serialize, supply immutable authenticated images and own GPU. */
int amd_navi10_load_ucode(const amd_navi10_ucode_io *,
                         const amd_navi10_ucode_image images[AMD_UCODE_COUNT]);
#endif
