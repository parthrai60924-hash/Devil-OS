#ifndef DEVIL_AR9285_REGULATORY_H
#define DEVIL_AR9285_REGULATORY_H
#include "ar9285.h"
/* Limits supplied by a validated board calibration parser and trusted local
 * regulatory policy, not by an AP or user-provided country string.
 * All powers are signed half-dBm; antenna gain is nonnegative half-dBi.
 * Bit zero denotes channel 1, bit twelve denotes channel 13.
 * Zero masks deny transmission. No default jurisdiction or board power. */
typedef struct {
    uint16_t regdomain[2],board_channels,local_channels,passive_channels;
    int16_t board_max[13],local_eirp[13],antenna_gain;
} ar9285_power_policy;
/* Calculate a conducted power ceiling; does not convert it into a hardware
 * gain index or authorize transmission. */
int ar9285_power_limit(const ar9285_info *,const ar9285_power_policy *,unsigned channel,int requested,int *limit);
#endif
