#include "intel_gen6_provider.h"
/* One engine for now. No assumption that PCI discovery proves ownership. */
static intel_gen6_engine_claim_fn owner;
static struct gpu_native native;
static intel_gen6_native adapter;
static intel_gen6_dma_pool pool;
static unsigned installed;
int intel_gen6_provider_set_owner(intel_gen6_engine_claim_fn fn){
 if(!fn||owner||installed)return 0;
 owner=fn;return 1;
}
static int provide(const pci_device_t *d,intel_gen6_boot_resources *out){
 if(!d||!out||!owner||pool.published||native.ready||d->vendor_id!=0x8086||
 (d->device_id!=0x0102&&d->device_id!=0x0106&&d->device_id!=0x010a))return 0;
 intel_gen6_engine_claim r={0};
 if(!owner(d,&r)||!r.ggtt||!r.ggtt->ggtt.ptes||!r.ggtt->ggtt.invalidate||
 !r.context||!r.ops.save||!r.ops.load||!r.ops.run||!r.pages||
 r.pages>r.ggtt->ggtt.count||!r.identity_dma)return 0;
 if(!intel_gen6_dma_pool_allocate(&pool,r.pages,r.identity_dma))return 0;
 *out=(intel_gen6_boot_resources){&native,&adapter,r.ggtt,r.context,
 pool.backing,pool.size,pool.scratch,r.ops,r.cookie};
 /* Conservatively pin until shutdown even if downstream registration fails. */
 pool.published=1;
 return 1;
}
int intel_gen6_provider_install(void){
 if(installed)return 1;
 if(!intel_gen6_boot_register_provider(provide))return 0;
 installed=1;return 1;
}
