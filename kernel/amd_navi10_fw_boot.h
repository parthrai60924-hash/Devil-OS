#ifndef DEVIL_AMD_NAVI10_FW_BOOT_H
#define DEVIL_AMD_NAVI10_FW_BOOT_H
#include "amd_navi10_ucode.h"
#include "amd_navi10.h"
typedef struct { const uint8_t *data; size_t bytes; const uint8_t *sha256; } amd_navi10_fw_blob;
typedef int (*amd_navi10_fw_claim)(const pci_device_t *,const amd_navi10_info *,
    const amd_navi10_fw_blob [AMD_UCODE_COUNT],amd_navi10_ucode_io *,
    amd_navi10_ucode_image [AMD_UCODE_COUNT]);
/* 1: microcode programmed, CP halted; 0: no safe owner/firmware;
 * -1: uncertain device state, owner must retain resources. */
int amd_navi10_fw_register_owner(amd_navi10_fw_claim);
int amd_navi10_fw_boot(const pci_device_t *,const amd_navi10_info *);
int amd_navi10_fw_dispatch(amd_navi10_fw_claim,const pci_device_t *,
    const amd_navi10_info *,const amd_navi10_fw_blob [AMD_UCODE_COUNT]);
/* Immutable firmware from the optional pinned upstream build. */
const amd_navi10_fw_blob *amd_navi10_fw_embedded(void);
/* Copy the verified embedded bundle descriptors (no hardware access). */
int amd_navi10_fw_embedded(amd_navi10_fw_blob [AMD_UCODE_COUNT]);
#endif
