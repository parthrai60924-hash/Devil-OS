#ifndef DEVIL_AR9285_TABLES_H
#define DEVIL_AR9285_TABLES_H
#include "ar9285_power.h"
typedef struct {
    uint8_t channel_bin[3],power[3][2][5],vpd[3][2][5];
    uint8_t cck[3][5],ofdm[3][5],ht20[3][9],ht40[3][9];
    uint8_t ctl_index[12],ctl_edges[12][8],gain_mask,overlap,ht40_delta;
} ar9285_tables;
int ar9285_read_tables(ar9285_read_word,void *,ar9285_tables *);
typedef struct {uint8_t gains[2],count,overlap,boundary[4],pdadc[128];} ar9285_pdadc;
/* Generate a 128-entry detector table for a 20 MHz channel from validated
 * EEPROM curves. Pure calculation; does not authorize RF transmission. */
int ar9285_generate_pdadc(const ar9285_tables *,unsigned channel,ar9285_pdadc *);
int ar9285_program_pdadc(const ar9285_reset_io *,const ar9285_pdadc *);
/* Targets must already include EEPROM CTL restrictions. For HT40 the caller
 * must separately establish width-specific regulatory permission and supply
 * its conducted ceiling; both constituent channels are checked here. */
typedef struct {unsigned primary,secondary;int16_t target[20];unsigned delta;} ar9285_ht_power;
int ar9285_program_ht_power(const ar9285_reset_io *,const ar9285_info *,
    const ar9285_power_policy *,const ar9285_ht_power *,int requested,int width_ceiling);
/* Pure CTL-limited targets. cfg_ctl is the trusted regulatory CTL group
 * (high nibble), not a raw EEPROM regdomain. HT40 requires a separately
 * established width-specific conducted ceiling. No RF permission implied.
 * On failure neither output is valid. */
int ar9285_calculate_rate_power(const ar9285_tables *,const ar9285_ctl_table *,
    const ar9285_info *,const ar9285_power_policy *,unsigned cfg_ctl,
    unsigned primary,unsigned secondary,int requested,int width_ceiling,
    ar9285_rate_power *,ar9285_ht_power *);
#endif
