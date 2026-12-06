#ifndef DEVIL_AR9285_H
#define DEVIL_AR9285_H
#include <stdint.h>
#include <stddef.h>
#include "ar9285_reset.h"
typedef struct {uint8_t mac[6];uint16_t regdomain[2],version,rf_silent;unsigned revision;} ar9285_info;
typedef int (*ar9285_read_word)(void *,unsigned,uint16_t *);
int ar9285_revision(uint32_t,unsigned *);
int ar9285_eeprom_read_info(ar9285_read_word,void *,ar9285_info *);
int ar9285_probe(void);
/* PCI subsystem identity of the successfully probed adapter. */
int ar9285_get_subsystem(uint32_t *);
/* Boot staging: validate PCI/MMIO and reserve DMA memory; radio stays off. */
int ar9285_boot_prepare(void);
const char *ar9285_status(void);
const ar9285_info *ar9285_get_info(void);
/* Explicit reset only; requires quiescent controller and working timer. */
int ar9285_reset(unsigned mode);
/* Raw 4K EEPROM CTL entries, not authorization to transmit. */
#define AR9285_CTL_COUNT 12
#define AR9285_CTL_EDGES 4
typedef struct { uint8_t fbin, power_half_dbm, flags; } ar9285_ctl_edge;
typedef struct { uint8_t index, count; ar9285_ctl_edge edge[AR9285_CTL_EDGES]; } ar9285_ctl_entry;
typedef struct { unsigned count; ar9285_ctl_entry entry[AR9285_CTL_COUNT]; } ar9285_ctl_table;
int ar9285_eeprom_read_ctl(ar9285_read_word,void *,ar9285_ctl_table *);
#endif
