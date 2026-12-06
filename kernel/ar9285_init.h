#ifndef DEVIL_AR9285_INIT_H
#define DEVIL_AR9285_INIT_H
#include "ar9285_tables.h"
#include "ar9285_transport.h"
/* Platform supplies authenticated policy, EEPROM reader, exclusive PCI
 * ownership, full MMIO mapping, pinned buffers and board-specific setup.
 * Board callback must configure analog PHY, channel and MAC queue, keeping
 * DMA stopped. verify must establish RF calibration quality and descriptor
 * power correctness independently before transport activation.
 * This interface is not a replacement for the platform PHY initialization. */
typedef struct {
    ar9285_transport *transport;
    ar9285_read_word eeprom;
    void *eeprom_ctx;
    const ar9285_power_policy *policy;
    const ar9285_rate_power *legacy; /* deprecated: targets derived from EEPROM */
    const ar9285_ht_power *ht; /* optional HT20 enable; targets ignored */
    int requested;
    unsigned high_power;
    int (*board_setup)(void *,const ar9285_info *,const ar9285_tables *,unsigned);
    int (*verify)(void *,unsigned,int);
    void *platform;
    /* Jurisdiction must come from trusted platform configuration, never AP hints. */
    char country[2];
    unsigned indoor;
    /* Trusted CTL regulatory group; zero selects conservative intersection. */
    unsigned ctl_group;
} ar9285_init_config;
enum { AR9285_INIT_OFF, AR9285_INIT_VALIDATED, AR9285_INIT_RESET,
    AR9285_INIT_BOARD, AR9285_INIT_CALIBRATED, AR9285_INIT_POWER,
    AR9285_INIT_READY, AR9285_INIT_ERROR };
typedef struct {unsigned state,failed_stage;int noise_dbm;unsigned pa_offset;} ar9285_init_result;
int ar9285_initialize(const ar9285_init_config *,ar9285_init_result *,wifi_transport *);
/* Serialized channel change between associations. Caller must detach and
 * stop the Wi-Fi manager first. The supplied configuration must contain
 * trusted policy; EEPROM targets are recalculated for the new channel.
 * On failed initialization the radio remains stopped; never resume an old
 * configuration without validating it again. */
int ar9285_switch_channel(const ar9285_init_config *,unsigned channel,
    ar9285_init_result *,wifi_transport *);
/* Trusted kernel platform provider: success attests exclusive ownership,
 * a reserved 64 KiB BAR aperture and coherent identity DMA; populate policy,
 * calibrated targets, callbacks and radio parameters. Keep inputs valid.
 * The provider refuses activation without a matching trusted profile. */
/* Only linked, trusted board code may supply this profile. No boot argument,
 * AP advertisement or user file is a trust source. The platform attestation
 * must independently establish exclusive ownership, the reserved BAR extent,
 * and coherent identity DMA for the exact device and allocated pages.
 * Board setup and RF verification are mandatory, not default-success stubs. */
typedef struct {
    ar9285_power_policy policy;
    uint8_t mac[6];
    char country[2];
    unsigned indoor,channel,queue,rate,tries,power,duration,high_power,ctl_group;
    int requested;
    int (*attest)(void *,const ar9285_info *,uint64_t,const ar9285_transport *);
    int (*board_setup)(void *,const ar9285_info *,const ar9285_tables *,unsigned);
    int (*verify)(void *,unsigned,int);
    void *ctx;
} ar9285_platform_profile;
/* Override in trusted board-specific kernel code with immutable profile data. */
const ar9285_platform_profile *ar9285_platform_profile_get(void);
/* Linked board catalogue: exact subsystem, revision, EEPROM version and
 * adapter identity. No wildcard matches or duplicate matches. */
typedef struct {
    uint32_t subsystem;
    unsigned revision;
    uint16_t eeprom_version;
    ar9285_platform_profile profile;
} ar9285_board_entry;
const ar9285_board_entry *ar9285_board_catalogue(unsigned *count);
const ar9285_platform_profile *ar9285_board_select(const ar9285_board_entry *,
    unsigned count,uint32_t subsystem,const ar9285_info *);
int ar9285_platform_boot_config(ar9285_init_config *,ar9285_transport *,uint64_t);
int ar9285_boot_activate(void);
const wifi_transport *ar9285_boot_transport(void);
#endif
