#ifndef DEVIL_AR9285_CAL_H
#define DEVIL_AR9285_CAL_H
#include "ar9285_reset.h"
/* Initial AGC/offset calibration only. Caller owns a quiescent radio with
 * initialized PHY, channel and board data. Does not establish TX readiness. */
int ar9285_agc_calibrate(const ar9285_reset_io *);
/* Receive-side calibration on an initialized, idle PHY. */
int ar9285_iq_calibrate(const ar9285_reset_io *);
int ar9285_noise_measure(const ar9285_reset_io *,int *dbm);
#endif
