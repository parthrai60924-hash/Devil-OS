#include <assert.h>
#include "amd_navi10_owner.h"
#include "amd_navi10_fw_boot.h"
#include "mmio.h"
static amd_navi10_engine_provider provider;
static int accepted,loads;
int amd_navi10_engine_install_provider(amd_navi10_engine_provider p){provider=p;return 1;}
int amd_navi10_fw_copy_verified(amd_navi10_fw_blob b[AMD_UCODE_COUNT]){(void)b;return 0;}
uint16_t pci_read_command(const pci_device_t *d){(void)d;return 0;}
volatile void *mmio_map_boot_window(uint64_t p,unsigned n){(void)p;(void)n;assert(0);return 0;}
static int attest(void *p,const pci_device_t *d,unsigned mode){(void)p;(void)d;assert(mode==AMD_OWNER_PSP);return accepted;}
static int psp(void *p){(void)p;loads++;return 1;}
int main(void){
 amd_navi10_owner_handoff h={.device={.vendor_id=0x1002,.device_id=0x731f,.class_code=3,.bus=1},
 .bar5_base=0x100000,.bar5_bytes=0x40000,.policy=AMD_OWNER_PSP,.attest=attest};
 amd_navi10_engine_resources r={0};amd_navi10_info info={0x100000,1024};
 assert(amd_navi10_owner_install()&&provider&&amd_navi10_owner_install());
 assert(!provider(&h.device,&info,&r));
 assert(!amd_navi10_owner_publish(&h));h.resources.psp_load=psp;
 assert(amd_navi10_owner_publish(&h)&&!amd_navi10_owner_publish(&h));
 assert(!provider(&h.device,&info,&r));accepted=1;
 h.device.bus=2;assert(!provider(&h.device,&info,&r));h.device.bus=1;
 assert(provider(&h.device,&info,&r)==1&&r.psp_load==psp&&!loads);
 assert(!provider(&h.device,&info,&r));
 return 0;
}
