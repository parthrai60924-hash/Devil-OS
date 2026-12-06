#ifndef DEVIL_ACPI_AP_RESTART_H
#define DEVIL_ACPI_AP_RESTART_H
#include "acpi_s3.h"
/* BSP-only post-S3 recovery coordinator. The platform must confirm that
 * each target is stopped, supply a dedicated reserved and identity-mapped
 * low-memory page per AP, and implement APIC startup and online detection.
 * A timeout does not permit reusing or relaunching a possibly running AP. */
enum {ACPI_AP_RESTART_MAX=64};
typedef struct {
    unsigned apic_id;
    void *page;
    uint32_t physical,cr3;
    uint64_t stack,entry;
} acpi_ap_restart_target;
typedef struct {
    void *ctx;
    int (*stopped)(void *,unsigned);
    int (*launch)(void *,unsigned,uint32_t);
    int (*online)(void *,unsigned);
    uint64_t (*now_us)(void *);
    void (*relax)(void *);
} acpi_ap_restart_ops;
typedef struct {unsigned count,prepared;uint64_t launched,online;unsigned uncertain;} acpi_ap_restart_state;
int acpi_ap_restart_prepare(acpi_ap_restart_state *,const acpi_ap_restart_target *,unsigned,unsigned);
int acpi_ap_restart_run(acpi_ap_restart_state *,const acpi_ap_restart_target *,const acpi_ap_restart_ops *,uint64_t);
#endif
