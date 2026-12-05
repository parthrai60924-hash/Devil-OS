
#include <stdint.h>
#include <limine.h>

#include "memory.h"
#include "serial.h"

#define DEVIL_MEMMAP_USABLE 0

__attribute__((used, section(".requests")))
static volatile struct limine_memmap_request memory_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0
};

static uint64_t total_usable_memory = 0;

int memory_init(void)
{
    total_usable_memory = 0;

    if (!memory_request.response) {
        serial_print("ERROR: Memory map unavailable\r\n");
        return 0;
    }

    struct limine_memmap_response *response =
        memory_request.response;

    if (!response->entries || response->entry_count == 0) {
        serial_print("ERROR: Memory map is empty\r\n");
        return 0;
    }

    for (uint64_t i = 0; i < response->entry_count; i++) {
        struct limine_memmap_entry *entry =
            response->entries[i];

        if (!entry)
            continue;

        if (entry->type == DEVIL_MEMMAP_USABLE) {
            if (UINT64_MAX - total_usable_memory < entry->length)
                return 0;

            total_usable_memory += entry->length;
        }
    }

    if (total_usable_memory == 0) {
        serial_print("ERROR: No usable RAM detected\r\n");
        return 0;
    }

    serial_print("RAM detection successful.\r\n");
    return 1;
}

uint64_t memory_get_usable_bytes(void)
{
    return total_usable_memory;
}
