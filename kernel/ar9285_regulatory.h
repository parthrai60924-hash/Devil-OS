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
/* Normalized 2.4 GHz regulatory rules from a verified platform database.
 * Frequencies in kHz; EIRP in half-dBm. Unknown flags deny use.
 * Caller must authenticate the database and establish jurisdiction and
 * board-specific permissions using trusted platform configuration.
 * This interface does not authenticate a database or infer a country. */
enum { AR9285_REG_NO_IR=1, AR9285_REG_DFS=2, AR9285_REG_INDOOR=4 };
typedef struct {
    uint32_t start_khz,end_khz,max_bw_khz;
    int16_t eirp;
    uint16_t flags;
} ar9285_reg_rule;
typedef struct {
    char country[2];
    const ar9285_reg_rule *rules;
    unsigned count;
} ar9285_reg_country;
/* Rebuild local channel permissions, denying channels with no matching rule.
 * On invalid input clears local permissions. Only 20 MHz channels supported. */
int ar9285_reg_apply(ar9285_power_policy *,const ar9285_reg_country *,unsigned countries,
    const char country[2],int indoor);
/* Apply only the database embedded by the authenticated build step. */
int ar9285_reg_apply_verified(ar9285_power_policy *,const char country[2],int indoor);
#endif
