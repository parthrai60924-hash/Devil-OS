#ifndef DEVIL_AR9285_CAL_H
#define DEVIL_AR9285_CAL_H
#include "ar9285_reset.h"
/* Initial AGC/offset calibration only. Caller owns a quiescent radio with
 * initialized PHY, channel and board data. Does not establish TX readiness. */
int ar9285_agc_calibrate(const ar9285_reset_io *);
/* Receive-side calibration on an initialized, idle PHY. */
int ar9285_iq_calibrate(const ar9285_reset_io *);
int ar9285_noise_measure(const ar9285_reset_io *,int *dbm);
/* PA offset calibration for revision 1.2, non-high-power board only.
 * Caller must supply validated EEPROM gain type and initialized analog PHY;
 * quiescent radio, exclusive ownership, external TX disabled.
 * Returns 1 with calibrated offset, 0 on error, 2 when high-power board
 * explicitly requires no PA offset calibration. */
int ar9285_pa_calibrate(const ar9285_reset_io *,unsigned revision,unsigned high_power,unsigned *offset);
/* Initial carrier leakage calibration on a board-initialized revision 1.2
 * PHY, with DMA stopped. ht20 selects the additional parallel stage.
 * Completion of the hardware calibration is not a certification of RF quality. */
int ar9285_cl_calibrate(const ar9285_reset_io *,unsigned revision,unsigned ht20);
#endif
