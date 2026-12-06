#ifndef DEVIL_AR9285_POWER_H
#define DEVIL_AR9285_POWER_H
#include "ar9285_regulatory.h"
/* Legacy 20 MHz rates in hardware register order (four rates per word).
 * Values are calibrated conducted half-dBm targets. Caller must supply
 * EEPROM-derived per-rate CTL limits and an already programmed PDADC table
 * for the same channel. This is not a complete power calibration driver. */
typedef struct {
    unsigned channel;
    int16_t rate_target[16];
} ar9285_rate_power;
int ar9285_power_words(const ar9285_info *,const ar9285_power_policy *,
                       const ar9285_rate_power *,int requested,uint32_t words[4]);
/* Only on a quiescent device, with exclusive ownership, TX/DMA disabled
 * and board/PDADC initialization completed. Readback failure requires reset.
 * Never enables TX, and does not configure HT or descriptor TPC. */
int ar9285_program_legacy_power(const ar9285_reset_io *,const ar9285_info *,
    const ar9285_power_policy *,const ar9285_rate_power *,int requested);
#endif
