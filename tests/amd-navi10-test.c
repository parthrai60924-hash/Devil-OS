#include "amd_navi10.h"
#include "mmio.h"
#include <assert.h>
static uint32_t mem=8192, b4=1,b5=0x80000000;
static unsigned maps;
uint32_t pci_config_read32(const pci_device_t *d,unsigned reg){(void)d;return reg==0?0x731f1002:reg==0x20?b4:b5;}
uint16_t pci_read_command(const pci_device_t *d){(void)d;return 2;}
volatile void *mmio_map_boot_window(uint64_t p,unsigned len){assert(p==0x8000378cull&&len==4);maps++;return &mem;}
int main(void){
 pci_device_t d={.vendor_id=0x1002,.device_id=0x731f,.class_code=3};
 amd_navi10_info i;
 assert(!amd_navi10_probe(&d,4,&i)&&!maps);
 b4=4;assert(!amd_navi10_probe(&d,65536,&i)&&!maps);b4=1;
 assert(amd_navi10_probe(&d,65536,&i)&&i.vram_mib==8192&&maps==1);
 mem=0;assert(!amd_navi10_probe(&d,65536,&i)&&!i.vram_mib);
 d.device_id=0x734f;assert(!amd_navi10_probe(&d,65536,&i)&&maps==2);
 return 0;
}
