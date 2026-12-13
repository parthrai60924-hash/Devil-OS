#ifndef DEVIL_INTEL_GEN6_NATIVE_H
#define DEVIL_INTEL_GEN6_NATIVE_H
#include "intel_gen6_device.h"
#include "gpu_native.h"
/* Single trusted context, exclusive reserved GGTT interval, serialized owner.
 * Backing DMA range and scratch must remain pinned and disjoint. Caller
 * supplies an initialized engine and synchronous residency/run callbacks.
 * Keep all structures live; no boot-time probe or engine initialization. */
typedef struct {
 int (*save)(void *,uint32_t,uint64_t,uint64_t,uint64_t);
 int (*load)(void *,uint32_t,uint64_t,uint64_t,uint64_t);
 int (*run)(void *,uint32_t,const uint32_t *,unsigned);
} intel_gen6_native_ops;
typedef struct {
 intel_gen6_device_ggtt *device;
 intel_gen6_native_ops ops;
 void *cookie;
 uint64_t dma,size,scratch;
 uint32_t context;
} intel_gen6_native;
int intel_gen6_native_bind(struct gpu_native *,intel_gen6_native *,intel_gen6_device_ggtt *,uint16_t,uint32_t,uint64_t,uint64_t,uint64_t,const intel_gen6_native_ops *,void *);
/* Boot-only provider: return success only after exclusive engine ownership,
 * GT power, reserved GGTT and pinned DMA resources are established. No
 * provider means no activation. Provider owns all returned storage. */
typedef struct {
 struct gpu_native *native;
 intel_gen6_native *adapter;
 intel_gen6_device_ggtt *ggtt;
 uint32_t context;
 uint64_t dma,size,scratch;
 intel_gen6_native_ops ops;
 void *cookie;
} intel_gen6_boot_resources;
typedef int (*intel_gen6_boot_provider)(const pci_device_t *,intel_gen6_boot_resources *);
int intel_gen6_boot_register_provider(intel_gen6_boot_provider);
unsigned intel_gen6_boot_activate(void);

/* Gen6 RCS ring initialization, only for a trusted owner of an already
 * disabled, idle engine with GT power and forcewake held. The ring is a
 * dedicated, pre-mapped 4 KiB GGTT page, pinned until engine shutdown.
 * The CPU mapping must be coherent with GPU DMA. Failure after register
 * writes requires owner recovery; never release backing on failure. */
typedef struct {
 const intel_mmio_window *window;
 volatile uint32_t *cpu;
 uint32_t ggtt_address;
 unsigned started, attempted;
} intel_gen6_ring;
int intel_gen6_ring_init(intel_gen6_ring *,int exclusive_idle_owner,
 int forcewake_held,unsigned poll_limit);

/* Trusted kernel packets only, with all referenced resources pinned.
 * Serialized owner holds GT power and forcewake throughout. Return 1
 * means queued, not completed; caller must fence before releasing resources.
 * Return -1 means uncertain submission; stop and recover before retry.
 * Return 0 means no submission. Packets must be complete and must not
 * modify ring control or escape the owner's trusted address space. */
int intel_gen6_ring_submit(intel_gen6_ring *,const uint32_t *,unsigned,
 int exclusive_owner,int forcewake_held,unsigned poll_limit);

/* Synchronous trusted RCS fence. Dedicated coherent pinned GGTT page
 * (not the ring or any job resource), first qword for completion and
 * second qword for workaround scratch. No concurrent submitters.
 * Return 1 only on GPU writeback; 0 if fence not queued; -1 on uncertain
 * completion, requiring recovery before releasing any pinned resources. */
int intel_gen6_ring_fence(intel_gen6_ring *,volatile uint32_t *page,
 uint32_t ggtt_address,int exclusive_owner,int forcewake_held,unsigned poll_limit);

/* Execute a trusted, complete Gen6 3D packet stream synchronously.
 * The owner must establish all pipeline state, validate packets, hold
 * exclusive RCS ownership and forcewake, and pin every referenced object.
 * The coherent fence page is dedicated and disjoint from all draw resources.
 * 1 = fenced, 0 = not submitted, -1 = uncertain (retain resources).
 * This is a transport for native rendering, not a shader compiler. */
int intel_gen6_render_execute(intel_gen6_ring *,const uint32_t *,unsigned,
 volatile uint32_t *,uint32_t,int,int,unsigned);

/* Minimal Gen6 3D pipeline selection and state-base configuration.
 * All bases refer to owner-validated pinned GGTT allocations. Bounds
 * are exclusive page-aligned addresses within those allocations.
 * Caller has already established a valid context and performed the
 * required pipeline-switch flush. Shader/stage state is not generated. */
typedef struct {
 uint32_t general,surface,dynamic,indirect,instruction;
 uint32_t general_end,dynamic_end,indirect_end,instruction_end;
} intel_gen6_pipeline_bases;
int intel_gen6_pipeline_encode(const intel_gen6_pipeline_bases *,uint32_t *,unsigned);

/* Trusted prepacked Gen6 stage payloads, excluding command headers.
 * The owner supplies compiler-specific shader binaries, URB allocation,
 * binding tables, constants and all valid stage fields. This encoder
 * validates framing only, not hardware semantics or GPU addresses. */
typedef struct {
 uint32_t vs[5],gs[6],clip[3],sf[19],wm[8];
} intel_gen6_stage_payloads;
int intel_gen6_stages_encode(const intel_gen6_stage_payloads *,uint32_t *,unsigned);

/* Assemble base and prepacked stage state and submit synchronously.
 * Caller must validate payload semantics, shader binaries, URB, binding
 * tables and all referenced pinned allocations, and perform required
 * pipeline transition flushes. This is not automatic shader compilation
 * or proof of successful rendering. Same return codes as render_execute. */
int intel_gen6_stages_activate(intel_gen6_ring *,
 const intel_gen6_pipeline_bases *,const intel_gen6_stage_payloads *,
 volatile uint32_t *,uint32_t,int,int,unsigned);

/* Sandy Bridge, one SIMD8 pixel kernel, no GS, scratch, push constants,
 * samplers, depth writes or discard. VUE = header, position, then tightly
 * packed perspective pixel varyings. One PS render target at binding 0.
 * Supply padded EU binary spans relative to instruction base and a populated
 * PS table relative to surface base. Owner validates binaries, surface
 * descriptors, raster state, actual hardware limits and pinned allocations.
 * Clear stale constants and perform required transition flushes beforehand. */
typedef struct {
 uint32_t offset,bytes,first_grf;
} intel_gen6_kernel_info;
typedef struct {
 intel_gen6_kernel_info vs,ps;
 uint32_t input_slots,varyings; /* 16-byte slots */
 uint32_t urb_bytes,max_entries,vs_threads,ps_threads;
 uint32_t surface_bytes,ps_table;
 uint32_t clip[3],sf_raster[6]; /* CLIP DW1-3, SF DW2-7 */
} intel_gen6_shader_info;
enum { INTEL_GEN6_STATE_WORDS=64 };
/* Returns 64 or 0. On rejection the destination is unchanged. */
int intel_gen6_shader_encode(const intel_gen6_pipeline_bases *,
 const intel_gen6_shader_info *,uint32_t *,unsigned);
/* Same ownership and completion contract as stages_activate. State only,
 * no primitive submission. Never invoked merely by discovering a device. */
int intel_gen6_shader_activate(intel_gen6_ring *,
 const intel_gen6_pipeline_bases *,const intel_gen6_shader_info *,
 volatile uint32_t *,uint32_t,int,int,unsigned);
#endif
