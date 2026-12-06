#include <assert.h>
#include "block_device.h"
#include "xhci.h"
static unsigned present=1,reads;
static uint64_t generation=10;
uint32_t ata_get_sector_count(void){return 0;}
int ata_ahci_capacity(uint64_t *n){(void)n;return 0;}
int ata_nvme_capacity(uint64_t *n){(void)n;return 0;}
int ata_read_sector(uint32_t n,uint16_t *p){(void)n;(void)p;return 0;}
int ata_ahci_read_sector(uint32_t n,uint16_t *p){(void)n;(void)p;return 0;}
int ata_nvme_read_sector(uint32_t n,uint16_t *p){(void)n;(void)p;return 0;}
int ata_write_sector(uint32_t n,const uint16_t *p){(void)n;(void)p;assert(0);return 0;}
int ata_ahci_fixture_write(uint32_t n,const uint16_t *p){(void)n;(void)p;assert(0);return 0;}
int ata_nvme_fixture_write(uint32_t n,const uint16_t *p){(void)n;(void)p;assert(0);return 0;}
int xhci_storage_identity(unsigned s,uint64_t *g,uint32_t *last){if(!present||s!=2)return 0;*g=generation;*last=15;return 1;}
int xhci_storage_first(unsigned *s,uint64_t *g,uint32_t *last){*s=2;return xhci_storage_identity(*s,g,last);}
int xhci_storage_read_sector(unsigned s,uint32_t n,void *p){assert(s==2&&n<16&&p);reads++;((uint16_t *)p)[0]=0x1234;return 1;}
int main(void){
    uint16_t p[256];
    block_device_select(BLOCK_USB_RO);
    assert(block_device_present()&&block_device_read_only()&&block_device_capacity()==16);
    assert(block_device_read(15,p)&&p[0]==0x1234&&reads==1);
    assert(!block_device_write(0,p)&&!block_device_read(16,p));
    present=0;assert(!block_device_present()&&!block_device_capacity()&&!block_device_read(0,p));
    present=1;generation++;assert(!block_device_present()&&!block_device_read(0,p));
    block_device_select(BLOCK_USB_RO);assert(block_device_read(0,p)&&reads==2);
    return 0;
}
