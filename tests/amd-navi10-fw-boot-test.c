#include <assert.h>
#include "amd_navi10_fw_boot.h"
#include "wifi_sha256.h"
static unsigned claims;
static int claim(const pci_device_t *d,const amd_navi10_info *info,
 const amd_navi10_fw_blob b[AMD_UCODE_COUNT],amd_navi10_ucode_io *io,
 amd_navi10_ucode_image im[AMD_UCODE_COUNT]){
    (void)d;(void)info;(void)b;(void)io;(void)im;claims++;return 0;
}
int main(void){
    uint8_t data[44]={0},hash[32];wifi_sha256(data,sizeof data,hash);
    amd_navi10_fw_blob b[3]={{data,sizeof data,hash},{data,sizeof data,hash},{data,sizeof data,hash}};
    pci_device_t d={0};d.vendor_id=0x1002;d.device_id=0x731f;d.class_code=3;
    amd_navi10_info info={0x100000,1024};
    assert(!amd_navi10_fw_dispatch(claim,&d,&info,b)&&claims==1);
    hash[0]^=1;assert(!amd_navi10_fw_dispatch(claim,&d,&info,b)&&claims==1);hash[0]^=1;
    d.device_id=0;assert(!amd_navi10_fw_dispatch(claim,&d,&info,b)&&claims==1);
    assert(!amd_navi10_fw_register_owner(0)&&amd_navi10_fw_register_owner(claim)&&!amd_navi10_fw_register_owner(claim));
    return 0;
}
