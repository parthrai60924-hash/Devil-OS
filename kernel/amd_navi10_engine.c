#include "amd_navi10_engine.h"
#define VA_LIMIT (1ULL<<48)
static int range(uint64_t start,uint64_t bytes){
 return start&&bytes&&start<VA_LIMIT&&bytes<=VA_LIMIT-start;
}
static int separate(uint64_t a,uint64_t na,uint64_t b,uint64_t nb){
 return a+na<=b||b+nb<=a;
}
static int check(const amd_navi10_engine_resources *r){
 if(!r||!r->ring_cpu||!r->fence_cpu||!r->prepare_vm||!r->program_ring||
 !r->start_cp||!r->read_rptr||!r->commit_wptr||!r->sync_fence||!r->delay_us||
 (!r->psp_load&&(!r->ucode.authorize||!r->ucode.verify||!r->ucode.sync||!r->ucode.delay_us))||
 !r->memory.ptes||!r->memory.vram||!r->memory.shadow||!r->memory.context||
 !r->memory.invalidate||!r->memory.sync||!r->memory.run||
 r->ring_dwords<64||r->ring_dwords>(1u<<20)||(r->ring_dwords&(r->ring_dwords-1))||
 !r->ring_align||(r->ring_align&(r->ring_align-1))||r->ring_align>r->ring_dwords/4||
 ((uintptr_t)r->ring_cpu&255u)||((uintptr_t)r->fence_cpu&3u)||
 (r->ring_va&255u)||(r->fence_va&3u))return 0;
 uint64_t bytes=(uint64_t)r->ring_dwords*4;
 if(!range(r->ring_va,bytes)||!range(r->fence_va,4)||
 !range(r->memory.va_base,r->memory.shadow_size)||
 !separate(r->ring_va,bytes,r->fence_va,4)||
 !separate(r->ring_va,bytes,r->memory.va_base,r->memory.shadow_size)||
 !separate(r->fence_va,4,r->memory.va_base,r->memory.shadow_size))return 0;
 if(!r->psp_load)for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
  const amd_navi10_ucode_image *im=&r->images[i];
  if(!range(im->gpu_va,im->pinned_bytes)||
   !separate(im->gpu_va,im->pinned_bytes,r->ring_va,bytes)||
   !separate(im->gpu_va,im->pinned_bytes,r->fence_va,4)||
   !separate(im->gpu_va,im->pinned_bytes,r->memory.va_base,r->memory.shadow_size))return 0;
 }
 return 1;
}
static int fault(amd_navi10_engine *e){e->state=AMD_ENGINE_FAULT;return -1;}
/* Serialized GPU MM callback. A failed doorbell or missing EOP may leave
 * work in flight. Keep all pins and invalidate the native registration. */
static int draw_fault(amd_navi10_engine *e){
 e->native.ready=0;
 e->native.mm.faulted=1;
 return fault(e);
}
static int draw_job(void *opaque,uint32_t ctx,const uint32_t *w,unsigned n){
 amd_navi10_engine *e=opaque;
 if(!e||e->state!=AMD_ENGINE_READY||!e->native.ready||e->native.mm.faulted||
    !w||!n)return 0;
 const amd_navi10_engine_resources *r=&e->resources;
 amd_navi10_draw d={0};
 if(ctx!=r->memory.context||!r->resolve_draw||
    r->resolve_draw(r->cookie,ctx,w,n,&d)!=1)return 0;
 uint64_t bytes=(uint64_t)d.state_dwords*4;
 if(!d.vertices||d.vertices%3||!d.instances||
    d.instances>UINT32_MAX/d.vertices||
    !d.state_dwords||d.state_dwords>0xfffff||(d.state_va&31u)||
    !range(d.state_va,bytes)||
    !separate(d.state_va,bytes,r->ring_va,(uint64_t)r->ring_dwords*4)||
    !separate(d.state_va,bytes,r->fence_va,4))return 0;
 amd_navi10_ring *q=&e->ring;
 if(q->wptr!=q->committed)return 0;
 uint32_t seq=e->sequence+1u;
 if(!seq)seq=1;
 /* GFX10 graphics IB, NUM_INSTANCES, DRAW_INDEX_AUTO, RELEASE_MEM.
  * Use CACHE_FLUSH_AND_INV_TS_EVENT at end of pipe, GL2 writeback
  * and GLM writeback/invalidate. WRITE_DATA alone cannot fence a draw. */
 const uint32_t event=0x14u|(5u<<8)|(3u<<12)|(1u<<21)|(1u<<22)|(3u<<25);
 uint32_t batch[]={
  amd_pm4_type3(PM4_IT_INDIRECT_BUFFER,4),(uint32_t)d.state_va,
  (uint32_t)(d.state_va>>32),d.state_dwords,
  amd_pm4_type3(0x2f,2),d.instances,
  amd_pm4_type3(0x2d,3),d.vertices,2,
  amd_pm4_type3(0x49,8),event,1u<<29,
  (uint32_t)r->fence_va,(uint32_t)(r->fence_va>>32),seq,0,0
 };
 unsigned count=sizeof(batch)/sizeof(batch[0]);
 unsigned pad=(0u-q->wptr-count)&(q->align-1);
 if(pad==1)pad+=q->align;
 if(amd_navi10_ring_space(q)<count+pad)return 0;
 *r->fence_cpu=0;
 __sync_synchronize();
 if(r->sync_fence(r->cookie,0)!=1)return draw_fault(e);
 if(!amd_navi10_ring_emit(q,batch,count))return 0;
 e->sequence=seq;
 __sync_synchronize();
 if(!amd_navi10_ring_commit(q))return draw_fault(e);
 for(unsigned i=0;i<50000;i++){
  if(r->sync_fence(r->cookie,1)!=1)return draw_fault(e);
  if(*r->fence_cpu==seq){__sync_synchronize();return 1;}
  r->delay_us(r->cookie,1);
 }
 return draw_fault(e);
}
int amd_navi10_engine_start(amd_navi10_engine *e,const pci_device_t *d,const amd_navi10_engine_resources *r){
 if(!e||e->state||!d||d->vendor_id!=0x1002||d->device_id!=0x731f||
 d->class_code!=3||!check(r))return 0;
 e->resources=*r;r=&e->resources;e->state=AMD_ENGINE_CLAIMED;
 if(r->prepare_vm(r->cookie)!=1)return fault(e);
 e->state=AMD_ENGINE_VM;
 if((r->psp_load?r->psp_load(r->cookie):amd_navi10_load_ucode(&r->ucode,r->images))!=1)return fault(e);
 e->state=AMD_ENGINE_UCODE;
 /* Type-2 NOP padding while hardware is still halted. */
 for(unsigned i=0;i<r->ring_dwords;i++)r->ring_cpu[i]=0x80000000u;
 *r->fence_cpu=0;__sync_synchronize();
 if(r->sync_fence(r->cookie,0)!=1||
 !amd_navi10_ring_init(&e->ring,r->ring_cpu,r->ring_dwords,r->ring_align,
 r->cookie,r->read_rptr,r->commit_wptr)||
 r->program_ring(r->cookie,r->ring_va,r->ring_dwords)!=1)return fault(e);
 e->state=AMD_ENGINE_RING;
 if(r->start_cp(r->cookie)!=1)return fault(e);
 e->state=AMD_ENGINE_CP;
 /* Registration requires actual GPU writeback, not just an MMIO read. */
 const uint32_t marker=0xa10f3e91u;
 if(!amd_navi10_ring_write_fence(&e->ring,r->fence_va,marker)||
 !amd_navi10_ring_commit(&e->ring))return fault(e);
 unsigned done=0;
 for(unsigned i=0;i<50000;i++){
  if(r->sync_fence(r->cookie,1)!=1)return fault(e);
  if(*r->fence_cpu==marker){done=1;break;}
  r->delay_us(r->cookie,1);
 }
 if(!done)return fault(e);
 e->state=AMD_ENGINE_FENCED;
 if(!amd_navi10_memory_bind(&e->adapter,&e->native,d,&r->memory))return fault(e);
 if(r->resolve_draw){e->adapter.engine=e;e->adapter.draw_job=draw_job;}
 e->state=AMD_ENGINE_READY;return 1;
}
static amd_navi10_engine_provider provider,fallback;
static amd_navi10_engine boot_engine;
int amd_navi10_engine_install_provider(amd_navi10_engine_provider p){
 if(!p||provider||boot_engine.state)return 0;
 provider=p;return 1;
}
int amd_navi10_engine_install_fallback(amd_navi10_engine_provider p){
 if(!p||fallback||boot_engine.state)return 0;
 fallback=p;return 1;
}
int amd_navi10_engine_boot_activate(const pci_device_t *d,const amd_navi10_info *info){
 if((!provider&&!fallback)||boot_engine.state||!d||!info||!info->register_base||!info->vram_mib||
 d->vendor_id!=0x1002||d->device_id!=0x731f||d->class_code!=3)return 0;
 amd_navi10_engine_resources r={0};
 int rc=provider?provider(d,info,&r):0;
 if(rc==0&&fallback){r=(amd_navi10_engine_resources){0};rc=fallback(d,info,&r);}
 if(rc<0){boot_engine.resources=r;return fault(&boot_engine);}
 if(rc!=1)return 0;
 rc=amd_navi10_engine_start(&boot_engine,d,&r);
 if(rc==0){boot_engine.resources=r;return fault(&boot_engine);}
 return rc;
}
