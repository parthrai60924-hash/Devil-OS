#ifndef DEVIL_MEMORY_H
#define DEVIL_MEMORY_H

#include <stdint.h>

int memory_init(void);

uint64_t memory_get_usable_bytes(void);
uint64_t memory_get_total_allocatable_bytes(void);
uint64_t memory_get_free_bytes(void);
uint64_t memory_get_used_bytes(void);
uint64_t memory_get_hhdm_offset(void);

/* Returns a physical address. Zero means allocation failed. */
uint64_t pmm_alloc_page(void);
uint64_t pmm_alloc_dma32_page(void);
uint64_t pmm_alloc_contiguous(unsigned count);

/* Frees a previously allocated physical page. */
void pmm_free_page(uint64_t physical_address);

void platform_acpi_init(void);
const char *platform_acpi_line(unsigned index);
unsigned platform_local_apics(void);
unsigned platform_ioapics(void);

/* Only return a mapped, firmware-reserved ACPI NVS range; never usable RAM. */
volatile void *memory_acpi_nvs(uint64_t physical,unsigned bytes);
#endif
