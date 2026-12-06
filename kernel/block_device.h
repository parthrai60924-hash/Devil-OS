#ifndef DEVIL_BLOCK_DEVICE_H
#define DEVIL_BLOCK_DEVICE_H
#include <stdint.h>
enum { BLOCK_ATA=0,BLOCK_AHCI_RO=1,BLOCK_NVME_RO=2,BLOCK_AHCI_RW=3,BLOCK_NVME_RW=4,BLOCK_USB_RO=5 };
void block_device_select(unsigned);
int block_device_present(void);
int block_device_read_only(void);
uint32_t block_device_capacity(void);
int block_device_read(uint32_t,uint16_t *);
int block_device_write(uint32_t,const uint16_t *);
#endif
