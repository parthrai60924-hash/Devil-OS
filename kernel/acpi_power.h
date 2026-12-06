#ifndef DEVIL_ACPI_POWER_H
#define DEVIL_ACPI_POWER_H
#include <stdint.h>
#include <stddef.h>
/* FADT and DSDT must already be mapped and checksum-validated. */
void acpi_power_configure(const uint8_t *,size_t,const uint8_t *,size_t);
int acpi_power_s5_available(void);
int acpi_power_reset_available(void);
int acpi_power_shutdown(void);
int acpi_power_reset(void);
/* Limited static Name(_S5_, Package(...)) recognizer; not an AML interpreter. */
int acpi_static_s5(const uint8_t *,size_t,unsigned *,unsigned *);
#endif
