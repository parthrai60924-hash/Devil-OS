#ifndef DEVIL_AMD_NAVI10_OWNER_H
#define DEVIL_AMD_NAVI10_OWNER_H
#include "amd_navi10_engine.h"
enum { AMD_OWNER_PSP=1, AMD_OWNER_DIRECT=2 };
/* Trusted kernel-only handoff, not a command-line or user-space ABI.
 * The publisher retains every mapping and allocation until reset/shutdown.
 * attest must confirm exclusive ownership, no active console/other clients,
 * safe power/reset state and actual authorized firmware-loading policy. */
typedef struct {
 pci_device_t device;
 uint64_t bar5_base,bar5_bytes;
 unsigned policy;
 int (*attest)(void *,const pci_device_t *,unsigned);
 amd_navi10_engine_resources resources;
} amd_navi10_owner_handoff;
int amd_navi10_owner_publish(const amd_navi10_owner_handoff *);
int amd_navi10_owner_install(void);
int amd_navi10_owner_claim(const pci_device_t *,const amd_navi10_info *,amd_navi10_engine_resources *);
#endif
