#ifndef DEVIL_AMD_NAVI10_ENGINE_H
#define DEVIL_AMD_NAVI10_ENGINE_H
#include "amd_navi10.h"
#include "amd_navi10_memory.h"
#include "amd_navi10_ring.h"
#include "amd_navi10_ucode.h"
/* Trusted owner resolves a job to a synchronized VMID0 state-only IB.
 * It must configure shaders, triangle-list topology, raster and targets,
 * validate vertex bounds, and keep all resources pinned until completion
 * or recovery. Never accept raw IB addresses from application commands. */
typedef struct {
 uint64_t state_va;
 uint32_t state_dwords,vertices,instances;
} amd_navi10_draw;
/* Boot-only serialized owner. Claim is independent of PCI enumeration and
 * must not disturb the console, firmware-owned devices or other engines.
 * Resources are pinned and nonoverlapping in CPU and GPU address spaces.
 * Stage callbacks: 1 complete, 0 refused, negative uncertain.
 * Any failure after a successful claim retains resources, no auto retry.
 * The owner must supply real power/GMC/VMID0/ring/CP operations. */
typedef struct {
 amd_navi10_memory_resources memory;
 amd_navi10_ucode_io ucode;
 amd_navi10_ucode_image images[AMD_UCODE_COUNT];
 volatile uint32_t *ring_cpu,*fence_cpu;
 uint64_t ring_va,fence_va;
 unsigned ring_dwords,ring_align;
 void *cookie;
 int (*prepare_vm)(void *);
 int (*program_ring)(void *,uint64_t,unsigned);
 int (*start_cp)(void *);
 int (*read_rptr)(void *,uint32_t *);
 int (*commit_wptr)(void *,uint32_t);
 int (*sync_fence)(void *,int);
 void (*delay_us)(void *,unsigned);
 /* Optional PSP path: owner must perform authenticated firmware loading and
  * confirm readiness with CP halted; never fall back to direct on failure. */
 int (*psp_load)(void *);
 /* Optional native triangle queue. Resolver is side-effect free and
  * returns 1 only for a validated job. Unrecognized jobs are rejected. */
 int (*resolve_draw)(void *,uint32_t,const uint32_t *,unsigned,amd_navi10_draw *);
} amd_navi10_engine_resources;
enum { AMD_ENGINE_EMPTY, AMD_ENGINE_CLAIMED, AMD_ENGINE_VM, AMD_ENGINE_UCODE,
 AMD_ENGINE_RING, AMD_ENGINE_CP, AMD_ENGINE_FENCED, AMD_ENGINE_READY, AMD_ENGINE_FAULT };
typedef struct {
 unsigned state;
 uint32_t sequence;
 amd_navi10_engine_resources resources;
 amd_navi10_ring ring;
 amd_navi10_memory adapter;
 struct gpu_native native;
} amd_navi10_engine;
typedef int (*amd_navi10_engine_provider)(const pci_device_t *,const amd_navi10_info *,amd_navi10_engine_resources *);
int amd_navi10_engine_start(amd_navi10_engine *,const pci_device_t *,const amd_navi10_engine_resources *);
int amd_navi10_engine_install_provider(amd_navi10_engine_provider);
/* Fallback only after a clean primary refusal; never after uncertainty. */
int amd_navi10_engine_install_fallback(amd_navi10_engine_provider);
int amd_navi10_engine_boot_activate(const pci_device_t *,const amd_navi10_info *);
#endif
