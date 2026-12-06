#include "block_device.h"
#include "ata.h"
#include "xhci.h"
static unsigned selected;
static uint32_t sectors;
static int writable;
static unsigned usb_slot;
static uint64_t usb_generation;
static int usb_valid(void){
    uint64_t generation;uint32_t last;
    return usb_generation&&xhci_storage_identity(usb_slot,&generation,&last)&&generation==usb_generation&&last<UINT32_MAX&&last+1==sectors;
}
static int is_ahci(void){return selected==BLOCK_AHCI_RO||selected==BLOCK_AHCI_RW;}
static int is_nvme(void){return selected==BLOCK_NVME_RO||selected==BLOCK_NVME_RW;}
void block_device_select(unsigned kind){
    selected=kind;sectors=0;writable=0;usb_slot=0;usb_generation=0;uint64_t n=0;
    if(kind==BLOCK_USB_RO){uint32_t last;if(xhci_storage_first(&usb_slot,&usb_generation,&last)&&last<UINT32_MAX)sectors=last+1;return;}
    if(kind==BLOCK_ATA){sectors=ata_get_sector_count();writable=sectors!=0;return;}
    int ok=is_ahci()?ata_ahci_capacity(&n):is_nvme()?ata_nvme_capacity(&n):0;
    if(!ok||n>UINT32_MAX)return;
    sectors=(uint32_t)n;
    /* Opt-in DVFS writable media: same exact marker and 64 MiB size as
       low-level write APIs. Never enable writes on an unmarked disk. */
    if((kind==BLOCK_AHCI_RW||kind==BLOCK_NVME_RW)&&sectors==131072){
        uint16_t first[256];static const char marker[]="DEVIL-OS-DISPOSABLE-WRITE-TEST-V1";
        if(block_device_read(0,first)){
            const uint8_t *b=(const uint8_t *)first;
            writable=1;
            for(unsigned i=0;i<512;i++)if(b[i]!=(i<sizeof(marker)-1?(uint8_t)marker[i]:0))writable=0;
        }
    }
}
int block_device_present(void){return sectors!=0&&(selected!=BLOCK_USB_RO||usb_valid());}
int block_device_read_only(void){return !writable;}
uint32_t block_device_capacity(void){return block_device_present()?sectors:0;}
int block_device_read(uint32_t lba,uint16_t *p){
    if(!p||lba>=sectors)return 0;
    if(selected==BLOCK_USB_RO)return usb_valid()&&xhci_storage_read_sector(usb_slot,lba,p);
    if(selected==BLOCK_ATA)return ata_read_sector(lba,p);
    if(is_ahci())return ata_ahci_read_sector(lba,p);
    if(is_nvme())return ata_nvme_read_sector(lba,p);
    return 0;
}
int block_device_write(uint32_t lba,const uint16_t *p){
    if(!writable||!p||lba>=sectors)return 0;
    if(selected==BLOCK_ATA)return ata_write_sector(lba,p);
    /* DVFS occupies only the final 80 sectors. */
    if(lba<sectors-80)return 0;
    if(selected==BLOCK_AHCI_RW)return ata_ahci_fixture_write(lba,p);
    if(selected==BLOCK_NVME_RW)return ata_nvme_fixture_write(lba,p);
    return 0;
}
