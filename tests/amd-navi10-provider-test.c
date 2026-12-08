#include "amd_navi10_provider.h"
#include "wifi_sha256.h"
#include <assert.h>
static _Alignas(4096) uint8_t ram[32*4096];
static unsigned next,live,limit=32;
static unsigned used[32];
uint64_t memory_get_hhdm_offset(void){return (uintptr_t)ram-4096;}
uint64_t pmm_alloc_contiguous(unsigned count){
 if(count>limit-next)return 0;
 unsigned start=next;next+=count;
 for(unsigned i=start;i<next;i++){assert(!used[i]);used[i]=1;live++;}
 return (uint64_t)(start+1)*4096;
}
void pmm_free_page(uint64_t pa){unsigned i=(unsigned)(pa/4096-1);assert(i<32&&used[i]);used[i]=0;live--;}
int amd_navi10_fw_copy_verified(amd_navi10_fw_blob b[AMD_UCODE_COUNT]){(void)b;return 0;}
int amd_navi10_owner_claim(const pci_device_t *d,const amd_navi10_info *i,amd_navi10_engine_resources *r){(void)d;(void)i;(void)r;return 0;}
static amd_navi10_engine_provider provider;
int amd_navi10_engine_install_fallback(amd_navi10_engine_provider p){provider=p;return 1;}
int main(void){
 static uint8_t data[44],digest[32];amd_navi10_fw_blob b[AMD_UCODE_COUNT];
 wifi_sha256(data,sizeof data,digest);
 for(unsigned i=0;i<AMD_UCODE_COUNT;i++)b[i]=(amd_navi10_fw_blob){data,sizeof data,digest};
 amd_navi10_pool p={0};
 data[0]=1;assert(!amd_navi10_pool_allocate(&p,b,2)&&!live);data[0]=0;
 limit=4;assert(!amd_navi10_pool_allocate(&p,b,2)&&!live&&!p.ring.pages);
 next=0;limit=32;
 assert(amd_navi10_pool_allocate(&p,b,2)&&live==7);
 assert(p.ring.cpu[0]==0&&p.shadow.pages==2&&p.firmware[2].pages==1);
 p.shadow.cpu[0]=7;
 amd_navi10_pool_release_unpublished(&p);assert(!live&&!p.shadow.pages&&ram[2*4096]==0);
 assert(amd_navi10_provider_install()&&provider&&amd_navi10_provider_install());
 return 0;
}
