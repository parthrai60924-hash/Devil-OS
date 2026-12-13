#ifndef DEVIL_AMD_NAVI10_MEMORY_H
#define DEVIL_AMD_NAVI10_MEMORY_H
#include "gpu_native.h"
#include "pci.h"
/* One trusted, serialized GFX10 VM. The physical engine owner must establish
 * VM root/VMID, exclusive leaf PTEs, CPU-visible VRAM, verified GPU bus
 * addresses, coherent pinned buffers and synchronous completion first.
 * The page table, VRAM, shadow, ring and fence storage must be disjoint.
 * All resources remain owned until independently verified engine shutdown.
 * No user command streams or automatic takeover of firmware/display state.
 * Reference: Linux amdgpu_vm.h GFX10 leaf PTE flags (V/R/W, NC memory type).
 */
typedef struct {
 volatile uint64_t *ptes;
 volatile uint8_t *vram;
 uint8_t *shadow;
 uint64_t va_base, vram_pa, vram_size, shadow_size;
 unsigned pages;
 uint32_t context;
 void *cookie;
 /* Publish PTE writes and invalidate/acknowledge the appropriate VM TLB.
  * Return exactly 1 only after completion. */
 int (*invalidate)(void *);
 /* Synchronize CPU access to VRAM: to_cpu=1 before reads, 0 after writes.
  * Return 1 on success, 0 on clean rejection, negative on uncertainty. */
 int (*sync)(void *,uint64_t,uint64_t,int);
 /* Trusted synchronous engine submission: 1 completed, 0 not submitted,
  * negative uncertain; must synchronize all GPU writes before success. */
 int (*run)(void *,uint32_t,const uint32_t *,unsigned);
} amd_navi10_memory_resources;
typedef struct {
 struct gpu_native *native;
 amd_navi10_memory_resources r;
 void *engine;
 int (*draw_job)(void *,uint32_t,const uint32_t *,unsigned);
} amd_navi10_memory;
int amd_navi10_memory_bind(amd_navi10_memory *,struct gpu_native *,const pci_device_t *,const amd_navi10_memory_resources *);
unsigned amd_navi10_memory_alloc(amd_navi10_memory *,uint64_t,uint64_t);
#endif
