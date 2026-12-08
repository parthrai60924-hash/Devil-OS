#ifndef DEVIL_AMD_NAVI10_PROVIDER_H
#define DEVIL_AMD_NAVI10_PROVIDER_H
#include "amd_navi10_engine.h"
#include "amd_navi10_fw_boot.h"
/* Boot PMM storage. Physical addresses are CPU physical, NOT GPU DMA
 * addresses. Owner must map through its validated DMA/IOMMU domain. */
typedef struct {
 uint64_t physical;
 uint8_t *cpu;
 unsigned pages;
} amd_navi10_pinned;
typedef struct {
 amd_navi10_pinned ring,fence,shadow,firmware[AMD_UCODE_COUNT];
} amd_navi10_pool;
/* Owner returns 1 only for exclusive device ownership and valid, stable
 * GPU mappings. Fill GPU addresses, VRAM/PTE and hardware callbacks in
 * resources; preserve allocated CPU pointers and sizes. 0 means no
 * hardware access or mappings survive; negative means keep all pages.
 * Claim must not start CP or change active display. */
typedef int (*amd_navi10_platform_claim)(const pci_device_t *,const amd_navi10_info *,
 const amd_navi10_pool *,amd_navi10_engine_resources *);
int amd_navi10_pool_allocate(amd_navi10_pool *,const amd_navi10_fw_blob [AMD_UCODE_COUNT],unsigned);
void amd_navi10_pool_release_unpublished(amd_navi10_pool *);
int amd_navi10_provider_set_owner(amd_navi10_platform_claim);
int amd_navi10_provider_install(void);
#endif
