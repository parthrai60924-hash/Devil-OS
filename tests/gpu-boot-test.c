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
static void shader_test(void){
 intel_gen6_pipeline_bases b={0x1000,0x3000,0x5000,0x7000,0x9000,
                               0x2000,0x6000,0x8000,0xa000};
 intel_gen6_shader_info s={
  .vs={0,128,1},.ps={128,256,2},.input_slots=3,.varyings=2,
  .urb_bytes=32768,.max_entries=127,.vs_threads=24,.ps_threads=40,
  .surface_bytes=4096,.ps_table=64,.clip={1,2,3},.sf_raster={4,5,6,7,8,9}
 };
 uint32_t w[65]={0};
 w[64]=0xdeadbeef;
 assert(intel_gen6_shader_encode(&b,&s,w,64)==64 && w[64]==0xdeadbeef);
 assert(w[11]==0x78050001 && w[12]==124 && !w[13]);
 assert(w[14]==0x78011302 && !w[15] && !w[16] && w[17]==64);
 assert(w[18]==0x78100004 && !w[19] && w[22]==0x101000 && w[23]==0x2e000001);
 assert(w[24]==0x78110005 && !w[30] && w[32]==1 && w[34]==3);
 assert(w[35]==0x78130012 && w[36]==0x800810 && w[37]==4 && w[42]==9);
 assert(w[55]==0x78140007 && w[56]==128 && w[57]==0x40000);
 assert(w[59]==0x20000 && w[60]==0x4e080001 && w[61]==0x200401 && !w[63]);
 s.varyings=15;
 assert(intel_gen6_shader_encode(&b,&s,w,64)==64 && w[12]==0x20054);
 s.input_slots=16;s.varyings=0;
 assert(intel_gen6_shader_encode(&b,&s,w,64)==64 && w[12]==0x1007c && w[61]==1);
 for(unsigned i=0;i<64;i++)w[i]=0xa55a;
 assert(!intel_gen6_shader_encode(&b,&s,w,63));
#define INVALID(field,value) do { intel_gen6_shader_info bad=s; bad.field=value; \
 assert(!intel_gen6_shader_encode(&b,&bad,w,64)); } while(0)
 INVALID(ps.offset,64); INVALID(vs.offset,1); INVALID(ps.bytes,0xffffffffu);
 INVALID(vs.first_grf,16); INVALID(ps_table,33); INVALID(ps_table,4096);
 INVALID(surface_bytes,0xffffffffu); INVALID(urb_bytes,6143); INVALID(max_entries,23);
 INVALID(ps_threads,0); INVALID(vs_threads,61); INVALID(varyings,17);
#undef INVALID
 b.instruction_end=b.instruction;
 assert(!intel_gen6_shader_encode(&b,&s,w,64));
 for(unsigned i=0;i<64;i++)assert(w[i]==0xa55a);
}
int main(void){
 shader_test();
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
