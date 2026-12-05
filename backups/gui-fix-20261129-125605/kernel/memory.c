#include <stdint.h>
#include <limine.h>

#include "memory.h"
#include "serial.h"

#define PAGE_SIZE           4096ULL
#define PAGE_MASK           (PAGE_SIZE - 1ULL)

#define PMM_MAX_PHYS_ADDR   (64ULL * 1024ULL * 1024ULL * 1024ULL)
#define PMM_MAX_PAGES       (PMM_MAX_PHYS_ADDR / PAGE_SIZE)
#define PMM_BITMAP_BYTES    (PMM_MAX_PAGES / 8ULL)

#define PMM_RESERVED_START  0x100000ULL

#define DEVIL_MEMMAP_USABLE LIMINE_MEMMAP_USABLE

/*
 * One bit per physical page:
 * 1 = unavailable or allocated
 * 0 = available
 *
 * Supports physical addresses up to 64 GiB.
 */
static uint8_t page_bitmap[PMM_BITMAP_BYTES];

static uint64_t total_usable_memory = 0;
static uint64_t total_allocatable_pages = 0;
static uint64_t allocated_pages = 0;
static uint64_t next_search_index = 0;
static uint64_t hhdm_offset = 0;

__attribute__((used, section(".requests")))
static volatile struct limine_memmap_request memory_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0
};

static void bitmap_set(uint64_t index)
{
    page_bitmap[index / 8ULL] |=
        (uint8_t)(1U << (index % 8ULL));
}

static void bitmap_clear(uint64_t index)
{
    page_bitmap[index / 8ULL] &=
        (uint8_t)~(1U << (index % 8ULL));
}

static int bitmap_test(uint64_t index)
{
    return (page_bitmap[index / 8ULL] &
            (uint8_t)(1U << (index % 8ULL))) != 0;
}

static int page_is_usable(uint64_t address)
{
    struct limine_memmap_response *response =
        memory_request.response;

    if (!response || !response->entries)
        return 0;

    if (address > UINT64_MAX - PAGE_SIZE)
        return 0;

    uint64_t page_end = address + PAGE_SIZE;

    for (uint64_t i = 0; i < response->entry_count; i++) {
        struct limine_memmap_entry *entry =
            response->entries[i];

        if (!entry || entry->type != DEVIL_MEMMAP_USABLE)
            continue;

        if (entry->base > UINT64_MAX - entry->length)
            continue;

        uint64_t region_end = entry->base + entry->length;

        if (address >= entry->base && page_end <= region_end)
            return 1;
    }

    return 0;
}

int memory_init(void)
{
    total_usable_memory = 0;
    total_allocatable_pages = 0;
    allocated_pages = 0;
    next_search_index = PMM_RESERVED_START / PAGE_SIZE;
    hhdm_offset = 0;

    /* Initially mark every page unavailable. */
    for (uint64_t i = 0; i < PMM_BITMAP_BYTES; i++)
        page_bitmap[i] = 0xFF;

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

    if (hhdm_request.response) {
        hhdm_offset = hhdm_request.response->offset;
        serial_print("HHDM detected.\r\n");
    } else {
        serial_print("WARNING: HHDM unavailable.\r\n");
    }

    for (uint64_t i = 0; i < response->entry_count; i++) {
        struct limine_memmap_entry *entry =
            response->entries[i];

        if (!entry)
            continue;

        if (entry->type != DEVIL_MEMMAP_USABLE)
            continue;

        if (UINT64_MAX - total_usable_memory < entry->length) {
            serial_print("ERROR: RAM size overflow\r\n");
            return 0;
        }

        total_usable_memory += entry->length;

        if (entry->base > UINT64_MAX - entry->length)
            continue;

        uint64_t start = entry->base;
        uint64_t end = entry->base + entry->length;

        /* Align start upward and end downward. */
        if (start > UINT64_MAX - PAGE_MASK)
            continue;

        start = (start + PAGE_MASK) & ~PAGE_MASK;
        end &= ~PAGE_MASK;

        /* Keep low physical memory reserved. */
        if (start < PMM_RESERVED_START)
            start = PMM_RESERVED_START;

        if (end > PMM_MAX_PHYS_ADDR)
            end = PMM_MAX_PHYS_ADDR;

        if (start >= end)
            continue;

        uint64_t first_page = start / PAGE_SIZE;
        uint64_t last_page = end / PAGE_SIZE;

        for (uint64_t page = first_page;
             page < last_page;
             page++) {

            if (page >= PMM_MAX_PAGES)
                break;

            if (bitmap_test(page)) {
                bitmap_clear(page);
                total_allocatable_pages++;
            }
        }
    }

    if (total_usable_memory == 0 ||
        total_allocatable_pages == 0) {
        serial_print("ERROR: No allocatable RAM detected\r\n");
        return 0;
    }

    serial_print("RAM detection successful.\r\n");
    serial_print("Physical Memory Manager initialized.\r\n");

    return 1;
}

uint64_t memory_get_usable_bytes(void)
{
    return total_usable_memory;
}

uint64_t memory_get_total_allocatable_bytes(void)
{
    return total_allocatable_pages * PAGE_SIZE;
}

uint64_t memory_get_free_bytes(void)
{
    return (total_allocatable_pages - allocated_pages) * PAGE_SIZE;
}

uint64_t memory_get_used_bytes(void)
{
    return allocated_pages * PAGE_SIZE;
}

uint64_t memory_get_hhdm_offset(void)
{
    return hhdm_offset;
}

uint64_t pmm_alloc_page(void)
{
    if (total_allocatable_pages == 0)
        return 0;

    /*
     * Search from the last successful allocation.
     * Wrap around once if necessary.
     */
    for (uint64_t pass = 0; pass < 2; pass++) {
        uint64_t start = (pass == 0)
            ? next_search_index
            : (PMM_RESERVED_START / PAGE_SIZE);

        uint64_t end = (pass == 0)
            ? PMM_MAX_PAGES
            : next_search_index;

        for (uint64_t page = start; page < end; page++) {
            if (!bitmap_test(page)) {
                bitmap_set(page);
                allocated_pages++;

                next_search_index = page + 1;

                if (next_search_index >= PMM_MAX_PAGES)
                    next_search_index =
                        PMM_RESERVED_START / PAGE_SIZE;

                return page * PAGE_SIZE;
            }
        }
    }

    return 0;
}

void pmm_free_page(uint64_t physical_address)
{
    if (physical_address == 0)
        return;

    if ((physical_address & PAGE_MASK) != 0)
        return;

    if (physical_address < PMM_RESERVED_START)
        return;

    if (physical_address >= PMM_MAX_PHYS_ADDR)
        return;

    uint64_t page = physical_address / PAGE_SIZE;

    /* Never free reserved or non-usable physical memory. */
    if (!page_is_usable(physical_address))
        return;

    /* A clear bit means this page is already free. */
    if (!bitmap_test(page))
        return;

    bitmap_clear(page);

    if (allocated_pages > 0)
        allocated_pages--;

    if (page < next_search_index)
        next_search_index = page;
}
