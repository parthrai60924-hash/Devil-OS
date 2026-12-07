#ifndef DEVIL_AMD_NAVI10_H
#define DEVIL_AMD_NAVI10_H
#include "pci.h"
typedef struct { uint64_t register_base; uint32_t vram_mib; } amd_navi10_info;
/* Caller must supply independently validated BAR5 length and exclusive
 * boot-time access to the device. Returns 1 for NBIO probe only. */
int amd_navi10_probe(const pci_device_t *d, uint64_t bar5_length, amd_navi10_info *out);
void amd_navi10_boot_probe(void);
#endif
