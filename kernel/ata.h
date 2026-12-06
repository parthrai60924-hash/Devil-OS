#ifndef DEVIL_ATA_H
#define DEVIL_ATA_H

#include <stdint.h>

int ata_init(void);
int ata_is_present(void);
const char *ata_get_model(void);
uint32_t ata_get_sector_count(void);
int ata_read_sector(uint32_t lba, uint16_t *buffer);
int ata_write_sector(uint32_t lba, const uint16_t *buffer);

int ata_ahci_test(uint32_t *checksum);
int ata_virtio_test(uint32_t *checksum);
int ata_nvme_test(uint32_t *checksum);

int ata_ahci_read_sector(uint32_t lba, uint16_t *buffer);
int ata_nvme_read_sector(uint32_t lba, uint16_t *buffer);

int ata_ahci_capacity(uint64_t *size);
int ata_nvme_capacity(uint64_t *size);

/* Only a deliberately marked disposable 64 MiB test image is writable. */
int ata_ahci_fixture_write(uint32_t lba,const uint16_t *buffer);
int ata_nvme_fixture_write(uint32_t lba,const uint16_t *buffer);
#endif
