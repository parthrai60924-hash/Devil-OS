#ifndef DEVIL_ACPI_SLEEP_H
#define DEVIL_ACPI_SLEEP_H
#include <stdint.h>
/* A platform supplies device quiesce, wake preparation and context restore.
 * No direct hardware access by the generic coordinator. */
enum { ACPI_SLEEP_UNSUPPORTED=0, ACPI_SLEEP_RESUMED=1, ACPI_SLEEP_FAILED=-1 };
typedef struct {
    void *ctx;
    int (*prepare)(void *,unsigned);
    int (*enter)(void *,unsigned,unsigned,unsigned);
    int (*resume)(void *,unsigned);
    void (*rollback)(void *,unsigned);
} acpi_sleep_ops;
int acpi_sleep_transition(const acpi_sleep_ops *,unsigned,unsigned,unsigned);
typedef struct {void *ctx;uint16_t (*read)(void *,uint16_t);void (*write)(void *,uint16_t,uint16_t);void (*relax)(void *);} acpi_pm_io;
typedef struct {uint16_t control_a,control_b,status_a,status_b; unsigned type_a,type_b;} acpi_fixed_sleep_config;
typedef acpi_fixed_sleep_config acpi_s1_config;
/* Only for a platform with verified S1 support, wake sources and quiesced devices. */
int acpi_s1_cycle(const acpi_pm_io *,const acpi_s1_config *,unsigned);
#endif
