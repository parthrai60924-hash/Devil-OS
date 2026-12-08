#ifndef DEVIL_AMD_NAVI10_GFXHUB_H
#define DEVIL_AMD_NAVI10_GFXHUB_H
#include <stdint.h>
#include <stddef.h>
/* GFX10.1 GFXHUB VMID0 only. Owner has initialized GMC apertures/cache,
 * verified power, stopped all clients, reserved an invalidation engine,
 * and prepared a pinned flat GART in the correct GPU MC address domain.
 * This does not configure the host IOMMU or MMHUB.
 * Never use on an active firmware console. Return 1 done, 0 refused,
 * -1 uncertain; retain all mappings until reset. */
typedef struct {
 volatile uint32_t *bar5;
 size_t bytes;
 void *cookie;
 int (*owned_idle)(void *);
 int (*publish_tables)(void *);
 void (*delay_us)(void *,unsigned);
 unsigned engine,ready,fault;
 /* Optional mock transport for host tests, not for physical registration. */
 uint32_t (*read)(void *,unsigned);
 void (*write)(void *,unsigned,uint32_t);
} amd_navi10_gfxhub;
int amd_navi10_gfxhub_init(amd_navi10_gfxhub *,uint64_t,uint64_t,uint64_t,uint64_t);
int amd_navi10_gfxhub_flush(void *);
#endif
