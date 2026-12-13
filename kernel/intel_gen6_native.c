#include "intel_gen6_native.h"
static int interval(intel_gen6_native *a,uint32_t ctx,uint64_t va,uint64_t size,unsigned *first,unsigned *pages){
 uint64_t base=(uint64_t)a->device->first*4096, span=(uint64_t)a->device->ggtt.count*4096;
 if(ctx!=a->context||!size||(va&4095)||(size&4095)||va<base||size>span||va-base>span-size)return 0;
 *first=(unsigned)((va-base)/4096);*pages=(unsigned)(size/4096);return 1;
}
static int backing(intel_gen6_native *a,uint64_t off,uint64_t size){
 return !(off&4095)&&size<=a->size&&off<=a->size-size;
}
static int map(void *p,uint32_t ctx,uint64_t va,uint64_t off,uint64_t size){
 intel_gen6_native *a=p;unsigned first,pages;
 return interval(a,ctx,va,size,&first,&pages)&&backing(a,off,size)&&intel_gen6_ggtt_map(&a->device->ggtt,first,a->dma+off,pages);
}
static int unmap(void *p,uint32_t ctx,uint64_t va,uint64_t size){
 intel_gen6_native *a=p;unsigned first,pages;
 return interval(a,ctx,va,size,&first,&pages)&&intel_gen6_ggtt_replace_scratch(&a->device->ggtt,first,pages,a->scratch);
}
static int save(void *p,uint32_t ctx,uint64_t va,uint64_t off,uint64_t size){
 intel_gen6_native *a=p;unsigned first,pages;
 if(!interval(a,ctx,va,size,&first,&pages)||!backing(a,off,size))return 0;
 return a->ops.save(a->cookie,ctx,va,off,size);
}
static int load(void *p,uint32_t ctx,uint64_t va,uint64_t off,uint64_t size){
 intel_gen6_native *a=p;unsigned first,pages;
 if(!interval(a,ctx,va,size,&first,&pages)||!backing(a,off,size))return 0;
 return a->ops.load(a->cookie,ctx,va,off,size);
}
static int run(void *p,uint32_t ctx,const uint32_t *words,unsigned count){
 intel_gen6_native *a=p;
 if(ctx!=a->context)return 0;
 return a->ops.run(a->cookie,ctx,words,count);
}
#include "vulkan_boot.h"
static int bind_engine(const pci_device_t *d,struct gpu_native *n,intel_gen6_native *a,intel_gen6_device_ggtt *g,uint16_t id,uint32_t ctx,uint64_t dma,uint64_t size,uint64_t scratch,const intel_gen6_native_ops *ops,void *cookie){
 uint32_t pte;
 const uint64_t limit=1ULL<<36;
 static const struct gpu_mm_ops callbacks={map,unmap,save,load,run};
 if(!n||n->ready||!a||a->device||!g||!g->ggtt.ptes||!g->ggtt.invalidate||!g->ggtt.count||
 (id!=0x0102&&id!=0x0106&&id!=0x010a)||!ctx||!ops||!ops->save||!ops->load||!ops->run||
 !size||(size&4095)||size>(uint64_t)g->ggtt.count*4096||
 !intel_gen6_pte(dma,&pte)||size>limit-dma||!intel_gen6_pte(scratch,&pte)||
 (scratch>=dma&&scratch-dma<size))return 0;
 *a=(intel_gen6_native){g,*ops,cookie,dma,size,scratch,ctx};
 int ok=d ? devil_vk_intel_ready(d,n,size,&callbacks,a)
          : gpu_native_bind(n,0x8086,id,size,&callbacks,a);
 if(!ok){
  /* Keep the adapter alive if PCI identity changed after binding. */
  if(!n->ready)*a=(intel_gen6_native){0};
  return 0;
 }
 return 1;
}

int intel_gen6_native_bind(struct gpu_native *n,intel_gen6_native *a,intel_gen6_device_ggtt *g,uint16_t id,uint32_t ctx,uint64_t dma,uint64_t size,uint64_t scratch,const intel_gen6_native_ops *ops,void *cookie){
 return bind_engine(0,n,a,g,id,ctx,dma,size,scratch,ops,cookie);
}

/* The boot scanner never maps or starts a live device without its owner. */

static intel_gen6_boot_provider provider;
static unsigned scanned,activated;
int intel_gen6_boot_register_provider(intel_gen6_boot_provider p){
 if(!p||provider||scanned)return 0;
 provider=p;return 1;
}
unsigned intel_gen6_boot_activate(void){
 if(scanned)return activated;
 scanned=1;
 if(!provider)return 0;
 for(unsigned i=0;i<pci_device_count();i++){
  const pci_device_t *d=pci_device_get(i);
  if(!d||d->vendor_id!=0x8086||d->class_code!=3||
    (d->device_id!=0x0102&&d->device_id!=0x0106&&d->device_id!=0x010a)||
    pci_config_read32(d,0)!=((uint32_t)d->device_id<<16|d->vendor_id))continue;
  intel_gen6_boot_resources r={0};
  if(!provider(d,&r))continue;
  if(bind_engine(d,r.native,r.adapter,r.ggtt,d->device_id,r.context,r.dma,r.size,r.scratch,&r.ops,r.cookie))activated++;
 }
 return activated;
}

/* Sandy Bridge render command streamer, 4 KiB ring. Do not reset an
 * enabled engine or infer ownership from its register state. */
enum { RCS_TAIL=0x2030, RCS_HEAD=0x2034, RCS_START=0x2038, RCS_CTL=0x203c };
int intel_gen6_ring_init(intel_gen6_ring *r,int owner,int awake,unsigned limit){
 if(!r||r->attempted||r->started||!owner||!awake||!limit||
 !r->window||!r->window->base||r->window->generation!=60||
 r->window->length<RCS_CTL+4||!r->cpu||
 ((uintptr_t)r->cpu&4095)||!r->ggtt_address||(r->ggtt_address&4095))return 0;
 volatile uint32_t *mm=(volatile uint32_t *)r->window->base;
 if(mm[RCS_CTL/4]&1u)return 0;
 r->attempted=1;
 for(unsigned i=0;i<1024;i++)r->cpu[i]=0; /* MI_NOOP */
 __sync_synchronize();
 mm[RCS_TAIL/4]=0;
 mm[RCS_HEAD/4]=0;
 mm[RCS_START/4]=r->ggtt_address;
 (void)mm[RCS_START/4];
 if((mm[RCS_START/4]&0xfffff000u)!=r->ggtt_address||
 (mm[RCS_HEAD/4]&0x001ffffcu)||(mm[RCS_TAIL/4]&0x001ffff8u))return 0;
 mm[RCS_CTL/4]=1u; /* 4 KiB length encoding zero, valid bit one */
 for(unsigned i=0;i<limit;i++){
  uint32_t ctl=mm[RCS_CTL/4];
  if((ctl&0x001ff001u)==1u){r->started=1;return 1;}
 }
 mm[RCS_CTL/4]=0;
 (void)mm[RCS_CTL/4];
 return 0;
}

int intel_gen6_ring_submit(intel_gen6_ring *r,const uint32_t *words,unsigned n,
 int owner,int awake,unsigned limit){
 if(!r||!r->started||!owner||!awake||!words||!n||n>64||!limit||
 !r->window||!r->window->base||!r->cpu)return 0;
 volatile uint32_t *mm=(volatile uint32_t *)r->window->base;
 unsigned bytes=((n+1u)&~1u)*4u;
 for(unsigned i=0;i<limit;i++){
  if((mm[RCS_CTL/4]&0x001ff001u)!=1u||
     (mm[RCS_START/4]&0xfffff000u)!=r->ggtt_address){r->started=0;return -1;}
  unsigned head=mm[RCS_HEAD/4]&0x001ffffcu;
  unsigned tail=mm[RCS_TAIL/4]&0x001ffff8u;
  if(head>=4096||tail>=4096){r->started=0;return -1;}
  /* Leave two cachelines unused to distinguish full from empty and
   * avoid overwriting the command streamer's prefetched region.
   * Pad to the end before wrapping so packets never straddle it. */
  unsigned pad=tail+bytes>4096?4096-tail:0;
  unsigned free=(head-tail-128u)&4095u;
  unsigned used=(tail-head)&4095u;
  if(used>4096-128u||free<bytes+pad)continue;
  for(unsigned j=0;j<pad/4;j++)r->cpu[tail/4+j]=0;
  unsigned pos=(tail+pad)&4095u;
  for(unsigned j=0;j<n;j++)r->cpu[pos/4+j]=words[j];
  if(n&1u)r->cpu[pos/4+n]=0;
  unsigned next=(pos+bytes)&4095u;
  __sync_synchronize();
  mm[RCS_TAIL/4]=next;
  if((mm[RCS_TAIL/4]&0x001ffff8u)!=next){r->started=0;return -1;}
  return 1;
 }
 return 0;
}

/* Gen6 PIPE_CONTROL: scoreboard stall and scratch post-sync workaround
 * precede the cache-flushing completion write. Dedicated coherent page
 * must be exclusively reserved by the owner for this fence. */
int intel_gen6_ring_fence(intel_gen6_ring *r,volatile uint32_t *page,
 uint32_t address,int owner,int awake,unsigned limit){
 if(!r||!r->started||!owner||!awake||!limit||!page||
 ((uintptr_t)page&4095)||!address||(address&4095)||
 address==r->ggtt_address||page==r->cpu)return 0;
 enum { PC=0x7a000003u, STALL=1u<<20, SCOREBOARD=1u<<1,
 QWRITE=1u<<14, RT_FLUSH=1u<<12, DEPTH_FLUSH=1u, GGTT=4u };
 const uint32_t marker=0x6f31a29bu;
 uint32_t scratch=(address+8u)|GGTT;
 uint32_t commands[18]={
 PC,STALL|SCOREBOARD,scratch,0,0,0,
 PC,QWRITE,scratch,0,0,0,
 PC,STALL|RT_FLUSH|DEPTH_FLUSH|QWRITE,address|GGTT,marker,0,0
 };
 page[0]=0;page[1]=0;
 __sync_synchronize();
 int rc=intel_gen6_ring_submit(r,commands,18,owner,awake,limit);
 if(rc!=1)return rc;
 for(unsigned i=0;i<limit;i++){
  if(page[0]==marker){
   __sync_synchronize();
   return 1;
  }
 }
 /* A timeout is not proof of cancellation. Retain all mappings. */
 r->started=0;
 return -1;
}

int intel_gen6_render_execute(intel_gen6_ring *r,const uint32_t *words,unsigned n,
 volatile uint32_t *page,uint32_t address,int owner,int awake,unsigned limit){
 /* Validate fence resources before publishing any drawing commands. */
 if(!r||!r->started||!owner||!awake||!limit||!page||
 ((uintptr_t)page&4095)||!address||(address&4095)||
 address==r->ggtt_address||page==r->cpu)return 0;
 int rc=intel_gen6_ring_submit(r,words,n,owner,awake,limit);
 if(rc!=1)return rc;
 rc=intel_gen6_ring_fence(r,page,address,owner,awake,limit);
 if(rc!=1){
  /* Even if the fence could not be queued, drawing was published.
   * Do not allow the caller to retry or release in-flight resources. */
  r->started=0;
  return -1;
 }
 return 1;
}

/* Sandy Bridge PIPELINE_SELECT (3D), STATE_BASE_ADDRESS (10 dwords).
 * Explicit modify-enable bits prevent inherited base state. */
int intel_gen6_pipeline_encode(const intel_gen6_pipeline_bases *s,uint32_t *out,unsigned capacity){
 if(!s||!out||capacity<11)return 0;
 const uint32_t bases[5]={s->general,s->surface,s->dynamic,s->indirect,s->instruction};
 const uint32_t ends[4]={s->general_end,s->dynamic_end,s->indirect_end,s->instruction_end};
 const unsigned bounded[4]={0,2,3,4};
 for(unsigned i=0;i<5;i++)if(!bases[i]||(bases[i]&4095u))return 0;
 for(unsigned i=0;i<4;i++)if((ends[i]&4095u)||ends[i]<=bases[bounded[i]])return 0;
 out[0]=0x69040000u;
 out[1]=0x61010008u;
 for(unsigned i=0;i<5;i++)out[2+i]=bases[i]|1u;
 for(unsigned i=0;i<4;i++)out[7+i]=(ends[i]-4096u)|1u;
 return 11;
}

/* Frame trusted Gen6 payloads; the caller must establish URB and
 * state pointers and follow the hardware's state transition rules. */
int intel_gen6_stages_encode(const intel_gen6_stage_payloads *s,uint32_t *out,unsigned capacity){
 if(!s||!out||capacity<46)return 0;
 const uint32_t *payload[5]={s->vs,s->gs,s->clip,s->sf,s->wm};
 const unsigned lengths[5]={5,6,3,19,8};
 unsigned pos=0;
 for(unsigned i=0;i<5;i++){
  out[pos++]=0x78100000u|(i<<16)|(lengths[i]-1u);
  for(unsigned j=0;j<lengths[i];j++)out[pos++]=payload[i][j];
 }
 return (int)pos;
}

int intel_gen6_stages_activate(intel_gen6_ring *r,
 const intel_gen6_pipeline_bases *bases,const intel_gen6_stage_payloads *stages,
 volatile uint32_t *fence,uint32_t fence_address,int owner,int awake,unsigned limit){
 uint32_t words[64];
 int n=intel_gen6_pipeline_encode(bases,words,64);
 if(n!=11)return 0;
 int m=intel_gen6_stages_encode(stages,words+n,64-(unsigned)n);
 if(m!=46)return 0;
 return intel_gen6_render_execute(r,words,(unsigned)(n+m),fence,fence_address,owner,awake,limit);
}

static int kernel_span(const intel_gen6_kernel_info *k,uint32_t limit){
 return !(k->offset&63u)&&k->bytes&&!(k->bytes&15u)&&
        k->offset<limit&&k->bytes<=limit-k->offset&&k->first_grf<16;
}

int intel_gen6_shader_encode(const intel_gen6_pipeline_bases *b,
 const intel_gen6_shader_info *s,uint32_t *out,unsigned capacity){
 uint32_t words[INTEL_GEN6_STATE_WORDS];
 if(!out||!s||capacity<INTEL_GEN6_STATE_WORDS||
    intel_gen6_pipeline_encode(b,words,11)!=11)return 0;
 uint32_t size=b->instruction_end-b->instruction;
 if(!kernel_span(&s->vs,size)||!kernel_span(&s->ps,size)||
    (s->vs.offset<s->ps.offset+s->ps.bytes&&s->ps.offset<s->vs.offset+s->vs.bytes)||
    !s->input_slots||s->input_slots>16||s->varyings>16||
    !s->vs_threads||s->vs_threads>60||!s->ps_threads||s->ps_threads>80||
    !s->surface_bytes||s->surface_bytes-1>UINT32_MAX-b->surface||
    (s->ps_table&31u)||s->ps_table>0xffe0u||
    s->ps_table>=s->surface_bytes||s->surface_bytes-s->ps_table<32)return 0;

 /* URB storage must fit both incoming attributes and the outgoing VUE.
  * Entries are sized in 128-byte rows and allocated in groups of four. */
 unsigned slots=s->varyings+2;
 if(slots<s->input_slots)slots=s->input_slots;
 unsigned rows=(slots+7)/8;
 unsigned entries=s->urb_bytes/(128*rows);
 if(entries>s->max_entries)entries=s->max_entries;
 if(entries>256)entries=256;
 entries&=~3u;
 if(entries<24)return 0;
 words[11]=0x78050001u; /* 3DSTATE_URB */
 words[12]=((rows-1)<<16)|entries;
 words[13]=0; /* GS disabled */
 words[14]=0x78011302u; /* modify VS, GS and PS binding table pointers */
 words[15]=words[16]=0;
 words[17]=s->ps_table;

 intel_gen6_stage_payloads p={0};
 p.vs[0]=s->vs.offset;
 p.vs[3]=(s->vs.first_grf<<20)|(((s->input_slots+1)/2)<<11);
 p.vs[4]=((s->vs_threads-1)<<25)|1u;
 p.gs[3]=1; /* disabled GS dispatch start GRF */
 for(unsigned i=0;i<3;i++)p.clip[i]=s->clip[i];
 /* Skip the VUE header and position. SF reads 32-byte pairs. */
 p.sf[0]=(s->varyings<<22)|(((s->varyings+1)/2)<<11)|(1u<<4);
 for(unsigned i=0;i<6;i++)p.sf[i+1]=s->sf_raster[i];
 p.wm[0]=s->ps.offset;
 p.wm[1]=1u<<18; /* one render target */
 p.wm[3]=s->ps.first_grf<<16;
 p.wm[4]=((s->ps_threads-1)<<25)|(1u<<19)|1u;
 p.wm[5]=(s->varyings<<20)|(s->varyings?1u<<10:0u)|1u;
 if(intel_gen6_stages_encode(&p,words+18,46)!=46)return 0;
 for(unsigned i=0;i<INTEL_GEN6_STATE_WORDS;i++)out[i]=words[i];
 return INTEL_GEN6_STATE_WORDS;
}

int intel_gen6_shader_activate(intel_gen6_ring *r,
 const intel_gen6_pipeline_bases *b,const intel_gen6_shader_info *s,
 volatile uint32_t *page,uint32_t address,int owner,int awake,unsigned limit){
 uint32_t words[INTEL_GEN6_STATE_WORDS];
 int n=intel_gen6_shader_encode(b,s,words,INTEL_GEN6_STATE_WORDS);
 if(!n)return 0;
 return intel_gen6_render_execute(r,words,(unsigned)n,page,address,owner,awake,limit);
}
