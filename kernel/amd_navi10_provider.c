#include "amd_navi10_provider.h"
#include "amd_navi10_owner.h"
#include "memory.h"
#include "wifi_sha256.h"
#define PAGE 4096ULL
#define LIMIT (1ULL<<48)
static int allocate(amd_navi10_pinned *p,unsigned count){
 uint64_t h=memory_get_hhdm_offset();
 if(!h||!count||count>4096)return 0;
 uint64_t bytes=(uint64_t)count*PAGE,pa=pmm_alloc_contiguous(count);
 if(!pa)return 0;
 if((pa&(PAGE-1))||pa>=LIMIT||bytes>LIMIT-pa||h>UINT64_MAX-pa||bytes-1>UINT64_MAX-(h+pa)){
  for(unsigned i=0;i<count;i++)pmm_free_page(pa+i*PAGE);
  return 0;
 }
 p->physical=pa;p->cpu=(uint8_t *)(uintptr_t)(h+pa);p->pages=count;
 for(uint64_t i=0;i<bytes;i++)p->cpu[i]=0;
 return 1;
}
static void release(amd_navi10_pinned *p){
 if(!p->pages)return;
 for(uint64_t i=0;i<(uint64_t)p->pages*PAGE;i++)p->cpu[i]=0;
 for(unsigned i=0;i<p->pages;i++)pmm_free_page(p->physical+i*PAGE);
 *p=(amd_navi10_pinned){0};
}
void amd_navi10_pool_release_unpublished(amd_navi10_pool *p){
 if(!p)return;
 for(unsigned i=0;i<AMD_UCODE_COUNT;i++)release(&p->firmware[i]);
 release(&p->shadow);release(&p->fence);release(&p->ring);
}
int amd_navi10_pool_allocate(amd_navi10_pool *p,const amd_navi10_fw_blob b[AMD_UCODE_COUNT],unsigned pages){
 if(!p||!b||!pages||pages>512||p->ring.pages||p->fence.pages||p->shadow.pages)return 0;
 for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
  if(p->firmware[i].pages||!b[i].data||!b[i].sha256||b[i].bytes<44||b[i].bytes>16u*1024u*1024u)return 0;
  uint8_t digest[32],diff=0;wifi_sha256(b[i].data,b[i].bytes,digest);
  for(unsigned j=0;j<32;j++)diff|=digest[j]^b[i].sha256[j];
  if(diff)return 0;
 }
 if(!allocate(&p->ring,1)||!allocate(&p->fence,1)||!allocate(&p->shadow,pages))goto fail;
 for(unsigned i=0;i<AMD_UCODE_COUNT;i++)
  if(!allocate(&p->firmware[i],(unsigned)((b[i].bytes+PAGE-1)/PAGE)))goto fail;
 return 1;
fail:
 amd_navi10_pool_release_unpublished(p);return 0;
}
static amd_navi10_platform_claim owner;
static amd_navi10_pool pool;
static unsigned installed,retained;
int amd_navi10_provider_set_owner(amd_navi10_platform_claim fn){
 if(!fn||owner||retained)return 0;
 owner=fn;return 1;
}
static int provide(const pci_device_t *d,const amd_navi10_info *info,amd_navi10_engine_resources *out){
 int claimed=amd_navi10_owner_claim(d,info,out);
 if(claimed!=0)return claimed;
 if(!owner||retained||!d||!info||!out||d->vendor_id!=0x1002||d->device_id!=0x731f||
 d->class_code!=3||!info->vram_mib||!info->register_base)return 0;
 amd_navi10_fw_blob b[AMD_UCODE_COUNT];
 if(!amd_navi10_fw_copy_verified(b)||!amd_navi10_pool_allocate(&pool,b,512))return 0;
 *out=(amd_navi10_engine_resources){0};
 out->ring_cpu=(volatile uint32_t *)pool.ring.cpu;out->ring_dwords=1024;out->ring_align=8;
 out->fence_cpu=(volatile uint32_t *)pool.fence.cpu;
 out->memory.shadow=pool.shadow.cpu;out->memory.shadow_size=512*PAGE;out->memory.pages=512;
 for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
  out->images[i].blob=b[i].data;out->images[i].blob_bytes=b[i].bytes;
  out->images[i].pinned_cpu=pool.firmware[i].cpu;out->images[i].pinned_bytes=pool.firmware[i].pages*PAGE;
 }
 int rc=owner(d,info,&pool,out);
 if(rc==0){amd_navi10_pool_release_unpublished(&pool);return 0;}
 retained=1;
 if(rc!=1||out->ring_cpu!=(volatile uint32_t *)pool.ring.cpu||out->ring_dwords!=1024||
 out->fence_cpu!=(volatile uint32_t *)pool.fence.cpu||out->memory.shadow!=pool.shadow.cpu||
 out->memory.shadow_size!=512*PAGE||out->memory.pages!=512)return -1;
 for(unsigned i=0;i<AMD_UCODE_COUNT;i++)
  if(out->images[i].blob!=b[i].data||out->images[i].blob_bytes!=b[i].bytes||
     out->images[i].pinned_cpu!=pool.firmware[i].cpu||out->images[i].pinned_bytes!=pool.firmware[i].pages*PAGE)return -1;
 return 1;
}
int amd_navi10_provider_install(void){
 if(installed)return 1;
 if(!amd_navi10_engine_install_fallback(provide))return 0;
 installed=1;return 1;
}
