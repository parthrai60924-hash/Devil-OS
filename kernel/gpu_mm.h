#ifndef DEVIL_GPU_MM_H
#define DEVIL_GPU_MM_H
#include <stdint.h>
#define GPU_MM_SLOTS 64
#define GPU_MM_QUEUES 4
#define GPU_MM_DEPTH 16
/* Single serialized kernel owner. Backend callbacks must be synchronous,
 * non-reentrant and transactional: failure preserves prior ownership.
 * A successful run must establish completion, not merely enqueue DMA.
 * Callbacks return 1 on success, 0 on a clean failure, and a negative
 * value if hardware ownership or completion is uncertain. Uncertain
 * results quarantine the entire manager; never reuse its DMA resources
 * until the device owner has independently proven the engine is idle.
 * Initialize only unused or independently recovered storage.
 * Object pins are queued references, not residency locks. */
struct gpu_mm_ops {
 int (*map)(void *,uint32_t,uint64_t,uint64_t,uint64_t);
 int (*unmap)(void *,uint32_t,uint64_t,uint64_t);
 int (*save)(void *,uint32_t,uint64_t,uint64_t,uint64_t);
 int (*load)(void *,uint32_t,uint64_t,uint64_t,uint64_t);
 int (*run)(void *,uint32_t,const uint32_t *,unsigned);
};
struct gpu_mm_object { uint64_t va,offset,size,age; uint32_t ctx,pins; unsigned live,resident,saved; };
struct gpu_mm_job { uint32_t ctx,object,words[64]; unsigned count,priority; uint64_t seq; };
struct gpu_mm_queue { struct gpu_mm_job jobs[GPU_MM_DEPTH]; unsigned count; };
struct gpu_mm { struct gpu_mm_ops ops; void *cookie; uint64_t size,clock; unsigned faulted; struct gpu_mm_object objects[GPU_MM_SLOTS]; struct gpu_mm_queue queues[GPU_MM_QUEUES]; };
int gpu_mm_init(struct gpu_mm *,uint64_t,const struct gpu_mm_ops *,void *);
unsigned gpu_mm_alloc(struct gpu_mm *,uint32_t,uint64_t,uint64_t);
int gpu_mm_resident(struct gpu_mm *,unsigned);
int gpu_mm_free(struct gpu_mm *,unsigned);
int gpu_mm_submit(struct gpu_mm *,unsigned,uint32_t,unsigned,unsigned,const uint32_t *,unsigned);
int gpu_mm_step(struct gpu_mm *);
int gpu_mm_faulted(const struct gpu_mm *);
#endif
