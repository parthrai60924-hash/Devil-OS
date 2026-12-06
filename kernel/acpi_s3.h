#ifndef DEVIL_ACPI_S3_H
#define DEVIL_ACPI_S3_H
#include <stdint.h>
#include <stddef.h>
typedef struct {uint32_t legacy;uint64_t extended;unsigned has_extended,has_ospm_flags,wake64;int armed;} acpi_facs_saved;
/* FACS must be firmware-owned ACPI NVS mapping; no checksum applies. */
int acpi_facs_arm(volatile uint8_t *,size_t,uint32_t,acpi_facs_saved *);
int acpi_facs_restore(volatile uint8_t *,size_t,acpi_facs_saved *);
/* Build a real-mode-to-long-mode trampoline in caller-reserved low memory.
 * CR3 must be a below-4GiB, 4-level physical page table that identity maps the
 * trampoline and maps the supplied 64-bit stack and entry. */
size_t acpi_s3_build(void *,size_t,uint32_t,uint32_t,uint64_t,uint64_t);
#endif
