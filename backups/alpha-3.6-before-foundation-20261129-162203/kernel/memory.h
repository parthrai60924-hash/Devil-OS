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

/* Frees a previously allocated physical page. */
void pmm_free_page(uint64_t physical_address);

#endif
