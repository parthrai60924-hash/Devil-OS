#include "block_device.h"
#include "ata.h"
static unsigned selected;
static uint32_t sectors;
void block_device_select(unsigned kind){
    selected=kind;sectors=0;uint64_t n=0;
    if(kind==BLOCK_ATA){sectors=ata_get_sector_count();return;}
    int ok=kind==BLOCK_AHCI_RO?ata_ahci_capacity(&n):kind==BLOCK_NVME_RO?ata_nvme_capacity(&n):0;
    /* Do not truncate capacity: VFS metadata is located at the actual end. */
    if(ok&&n<=UINT32_MAX)sectors=(uint32_t)n;
}
int block_device_present(void){return sectors!=0;}
int block_device_read_only(void){return selected!=BLOCK_ATA;}
uint32_t block_device_capacity(void){return sectors;}
int block_device_read(uint32_t lba,uint16_t *p){
    if(!p||lba>=sectors)return 0;
    if(selected==BLOCK_ATA)return ata_read_sector(lba,p);
    if(selected==BLOCK_AHCI_RO)return ata_ahci_read_sector(lba,p);
    if(selected==BLOCK_NVME_RO)return ata_nvme_read_sector(lba,p);
    return 0;
}
int block_device_write(uint32_t lba,const uint16_t *p){
    return selected==BLOCK_ATA&&p&&lba<sectors&&ata_write_sector(lba,p);
}
