#include "mmio.h"
#include "memory.h"

#define PAGE_SIZE 4096u
#define PAGE_ADDRESS 0x000ffffffffff000ull
#define MMIO_ROOT_SLOT 388u
#define MMIO_VIRTUAL_BASE (0xffff000000000000ull | ((uint64_t)MMIO_ROOT_SLOT << 39))

enum { TABLE_ENTRIES = 512, WINDOW_TABLES = 16 };
static volatile uint64_t *directory;
static volatile uint64_t *page_tables[WINDOW_TABLES];
static unsigned next_page;

static volatile uint64_t *allocate_table(uint64_t hhdm, uint64_t *physical)
{
    *physical = pmm_alloc_page();
    if (!*physical)
        return 0;

    volatile uint64_t *table = (volatile uint64_t *)(hhdm + *physical);
    for (unsigned i = 0; i < TABLE_ENTRIES; i++)
        table[i] = 0;
    return table;
}

static int open_window(uint64_t hhdm)
{
    if (directory)
        return 1;

    uint64_t cr3, cr4;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile ("mov %%cr4, %0" : "=r"(cr4));
    if (cr4 & (1u << 12))
        return 0;

    volatile uint64_t *root = (volatile uint64_t *)(hhdm + (cr3 & PAGE_ADDRESS));
    if (root[MMIO_ROOT_SLOT])
        return 0;

    uint64_t pdpt_phys, directory_phys;
    volatile uint64_t *pdpt = allocate_table(hhdm, &pdpt_phys);
    if (!pdpt)
        return 0;
    directory = allocate_table(hhdm, &directory_phys);
    if (!directory) {
        pmm_free_page(pdpt_phys);
        return 0;
    }

    pdpt[0] = directory_phys | 3u;
    root[MMIO_ROOT_SLOT] = pdpt_phys | 3u;
    return 1;
}

volatile void *mmio_map_boot_window(uint64_t physical, unsigned length)
{
    uint64_t offset = physical & (PAGE_SIZE - 1);
    uint64_t pages = (offset + length + PAGE_SIZE - 1) / PAGE_SIZE;
    uint64_t hhdm = memory_get_hhdm_offset();
    if (!hhdm || !length || pages > WINDOW_TABLES * TABLE_ENTRIES - next_page ||
        physical > (PAGE_ADDRESS | (PAGE_SIZE - 1)) ||
        (physical & PAGE_ADDRESS) + pages * PAGE_SIZE - 1 > (PAGE_ADDRESS | (PAGE_SIZE - 1)) ||
        !open_window(hhdm))
        return 0;

    unsigned first = next_page / TABLE_ENTRIES;
    unsigned last = (next_page + pages - 1) / TABLE_ENTRIES;
    /* Previously mapped pages form one contiguous prefix. Skip its last
     * table if there is still room in it. */
    unsigned allocate_from = first + (page_tables[first] != 0);
    for (unsigned i = allocate_from; i <= last; i++) {
        uint64_t address;
        page_tables[i] = allocate_table(hhdm, &address);
        if (!page_tables[i]) {
            while (i > allocate_from) {
                i--;
                pmm_free_page(directory[i] & PAGE_ADDRESS);
                directory[i] = 0;
                page_tables[i] = 0;
            }
            return 0;
        }
        directory[i] = address | 3u;
    }

    uint64_t mapped = MMIO_VIRTUAL_BASE + (uint64_t)next_page * PAGE_SIZE + offset;
    uint64_t page_base = physical & PAGE_ADDRESS;
    for (unsigned i = 0; i < pages; i++) {
        unsigned index = next_page + i;
        page_tables[index / TABLE_ENTRIES][index % TABLE_ENTRIES] =
            (page_base + i * PAGE_SIZE) | 0x1bu;
    }
    next_page += pages;
    return (volatile void *)mapped;
}
