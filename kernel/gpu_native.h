#ifndef DEVIL_GPU_NATIVE_H
#define DEVIL_GPU_NATIVE_H
#include "gpu_mm.h"
#include <stdint.h>
/* Native backend must own an initialized engine and provide synchronous
 * completion, page-table mapping and lossless residency callbacks.
 * Registration is not hardware initialization. Serialized kernel owner. */
struct gpu_native {
 struct gpu_mm mm;
 uint16_t vendor,device;
 unsigned ready;
};
int gpu_native_bind(struct gpu_native *,uint16_t,uint16_t,uint64_t,const struct gpu_mm_ops *,void *);
int gpu_native_submit(struct gpu_native *,unsigned,uint32_t,unsigned,unsigned,const uint32_t *,unsigned);
int gpu_native_poll(struct gpu_native *);
#endif
