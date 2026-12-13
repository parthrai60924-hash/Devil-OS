#include "intel_gen6_native.h"
#include "vulkan_boot.h"
#include <assert.h>
static pci_device_t cards[]={
 {.class_code=3,.vendor_id=0x8086,.device_id=0x0102},
 {.class_code=3,.vendor_id=0x1002,.device_id=0x731f,.slot=1}
};
unsigned pci_device_count(void){return 2;}
const pci_device_t *pci_device_get(unsigned i){return i<2?cards+i:0;}
uint32_t pci_config_read32(const pci_device_t *d,unsigned offset){
 assert(!offset);
 return ((uint32_t)d->device_id<<16)|d->vendor_id;
}
static void invalidate(void *p){(void)p;}
static int copy(void *p,uint32_t c,uint64_t v,uint64_t o,uint64_t s){
 (void)p;(void)c;(void)v;(void)o;(void)s;return 0;
}
static int unmap(void *p,uint32_t c,uint64_t v,uint64_t s){return copy(p,c,v,0,s);}
static int run(void *p,uint32_t c,const uint32_t *w,unsigned n){
 (void)p;(void)c;(void)w;(void)n;return 0;
}
static struct gpu_native intel,amd,duplicate;
static int provide(const pci_device_t *d,intel_gen6_boot_resources *r){
 static uint32_t ptes[16];
 static intel_gen6_device_ggtt g={.ggtt={ptes,16,invalidate,0}};
 static intel_gen6_native adapter;
 assert(d==cards);
 *r=(intel_gen6_boot_resources){&intel,&adapter,&g,1,0x100000,65536,0x200000,{copy,copy,run},0};
 return 1;
}
int main(void){
 struct gpu_mm_ops ops={copy,unmap,copy,copy,run};
 assert(intel_gen6_boot_register_provider(provide));
 assert(intel_gen6_boot_activate()==1 && intel.ready && devil_vk_boot_connected()==1);
 assert(!devil_vk_amd_ready(cards,&amd,65536,&ops,&amd) && !amd.ready);
 assert(devil_vk_amd_ready(cards+1,&amd,65536,&ops,&amd));
 assert(!devil_vk_amd_ready(cards+1,&duplicate,65536,&ops,&duplicate) && !duplicate.ready);
 assert(intel_gen6_boot_activate()==1 && devil_vk_boot_connected()==2);
 cards[1].revision++;
 assert(devil_vk_boot_scan()==1);
 intel_gen6_stage_payloads stages={0};
 uint32_t words[47]={0};
 stages.vs[0]=128; stages.wm[7]=256;
 assert(!intel_gen6_stages_encode(&stages,words,45) && !words[0]);
 assert(intel_gen6_stages_encode(&stages,words,46)==46);
 assert(words[0]==0x78100004 && words[1]==128 && words[6]==0x78110005);
 assert(words[13]==0x78120002 && words[17]==0x78130012);
 assert(words[37]==0x78140007 && words[45]==256 && !words[46]);
}
