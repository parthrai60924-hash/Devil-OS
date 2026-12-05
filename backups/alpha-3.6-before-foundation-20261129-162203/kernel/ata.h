#ifndef DEVIL_ATA_H
#define DEVIL_ATA_H

#include <stdint.h>

int ata_init(void);
int ata_is_present(void);
const char *ata_get_model(void);
uint32_t ata_get_sector_count(void);
int ata_read_sector(uint32_t lba, uint16_t *buffer);
int ata_write_sector(uint32_t lba, const uint16_t *buffer);

#endif
