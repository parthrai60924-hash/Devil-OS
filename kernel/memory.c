#include <stdint.h>
#include <limine.h>

#include "memory.h"
#include "pci.h"
#include "acpi_power.h"
#include "serial.h"
#include "mmio.h"
#include "timer.h"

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

uint64_t pmm_alloc_contiguous(unsigned count)
{
    if (!count || count > total_allocatable_pages - allocated_pages)
        return 0;

    const uint64_t first = PMM_RESERVED_START / PAGE_SIZE;
    for (unsigned pass = 0; pass < 2; pass++) {
        uint64_t start = pass == 0 ? next_search_index : first;
        uint64_t end = pass == 0 ? PMM_MAX_PAGES : next_search_index + count - 1;
        if (end > PMM_MAX_PAGES)
            end = PMM_MAX_PAGES;
        unsigned free_run = 0;
        for (uint64_t page = start; page < end; page++) {
            if (bitmap_test(page)) {
                free_run = 0;
                continue;
            }
            if (++free_run != count)
                continue;
            uint64_t first_page = page + 1 - count;
            for (uint64_t member = first_page; member <= page; member++)
                bitmap_set(member);
            allocated_pages += count;
            next_search_index = page + 1 < PMM_MAX_PAGES ? page + 1 : first;
            return first_page * PAGE_SIZE;
        }
    }
    return 0;
}

/* Serialized PMM access, as with the existing allocator. */
uint64_t pmm_alloc_dma32_page(void)
{
    if (allocated_pages >= total_allocatable_pages)
        return 0;
    const uint64_t end = 0x100000000ULL / PAGE_SIZE;
    for (uint64_t page = PMM_RESERVED_START / PAGE_SIZE; page < end; page++) {
        if (bitmap_test(page))
            continue;
        bitmap_set(page);
        allocated_pages++;
        return page * PAGE_SIZE;
    }
    return 0;
}

uint64_t pmm_alloc_page(void)
{
    return pmm_alloc_contiguous(1);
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

__attribute__((used, section(".requests")))
static volatile struct limine_rsdp_request acpi_request = {
    .id = LIMINE_RSDP_REQUEST_ID,
    .revision = 0
};

static const char *acpi_status = "ACPI ROOT UNAVAILABLE";
static unsigned acpi_flags;
static unsigned acpi_ioapics;
static unsigned acpi_local_apics;

enum { ACPI_FADT = 1, ACPI_MADT = 2, ACPI_HPET = 4, ACPI_COUNTER = 8 };

static uint32_t acpi_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t acpi_u64(const uint8_t *p)
{
    return acpi_u32(p) | (uint64_t)acpi_u32(p + 4) << 32;
}

static int acpi_signature(const uint8_t *p, const char *expected)
{
    for (unsigned i = 0; expected[i]; i++)
        if (p[i] != (uint8_t)expected[i])
            return 0;
    return 1;
}

static int acpi_checksum(const uint8_t *p, unsigned length)
{
    uint8_t sum = 0;
    for (unsigned i = 0; i < length; i++)
        sum += p[i];
    return sum == 0;
}

static const uint8_t *acpi_map(uint64_t physical, unsigned size)
{
    const struct limine_memmap_response *map = memory_request.response;
    if (!map || !hhdm_offset || !physical)
        return 0;
    for (uint64_t i = 0; i < map->entry_count; i++) {
        const struct limine_memmap_entry *e = map->entries[i];
        if (!e || (e->type != LIMINE_MEMMAP_ACPI_RECLAIMABLE &&
                   e->type != LIMINE_MEMMAP_ACPI_NVS &&
                   e->type != LIMINE_MEMMAP_RESERVED_MAPPED) || physical < e->base)
            continue;
        uint64_t offset = physical - e->base;
        if (offset <= e->length && size <= e->length - offset)
            return (const uint8_t *)(hhdm_offset + physical);
    }
    return 0;
}

static const uint8_t *acpi_table(uint64_t address)
{
    const uint8_t *header = acpi_map(address, 36);
    if (!header)
        return 0;
    unsigned length = acpi_u32(header + 4);
    if (length < 36 || length > 1048576)
        return 0;
    const uint8_t *table = acpi_map(address, length);
    return table && acpi_checksum(table, length) ? table : 0;
}

static void acpi_scan_madt(const uint8_t *table, unsigned length)
{
    unsigned local = 0, io = 0;
    unsigned override_count = 0, timer_flags = 0;
    uint32_t io_base = 0, gsi_base = 0, timer_gsi = 0;
    for (unsigned cursor = 44; cursor < length;) {
        unsigned remaining = length - cursor;
        if (remaining < 2)
            return;
        const uint8_t *entry = table + cursor;
        unsigned size = entry[1];
        if (size < 2 || size > remaining)
            return;
        if (entry[0] == 0 && size >= 8 && (acpi_u32(entry + 4) & 1))
            local++;
        if (entry[0] == 9 && size >= 16 && (acpi_u32(entry + 8) & 1))
            local++;
        if (entry[0] == 1 && size >= 12) {
            io++;
            io_base = acpi_u32(entry + 4);
            gsi_base = acpi_u32(entry + 8);
        }
        if (entry[0] == 2 && size >= 10 && entry[2] == 0 && entry[3] == 0) {
            override_count++;
            timer_gsi = acpi_u32(entry + 4);
            timer_flags = entry[8] | (unsigned)entry[9] << 8;
        }
        cursor += size;
    }
    acpi_flags |= ACPI_MADT;
    acpi_local_apics = local;
    acpi_ioapics = io;
    serial_print("ACPI: MADT interrupt topology decoded.\r\n");
    /* PIT is routed explicitly to the BSP by timer_enable_ioapic. Multiple
     * enumerated CPUs do not invalidate a single-IOAPIC legacy IRQ route. */
    if (local >= 1 && io == 1 && override_count <= 1 && (acpi_u32(table + 40) & 1))
        timer_enable_ioapic(acpi_u32(table + 36), io_base, gsi_base, timer_gsi, timer_flags);
}

static void acpi_probe_hpet(const uint8_t *table)
{
    uint64_t base = acpi_u64(table + 44);
    if (table[40] != 0 || !base || (base & 4095))
        return;
    volatile uint64_t *hpet = mmio_map_boot_window(base, 4096);
    if (!hpet)
        return;
    uint64_t capabilities = hpet[0];
    uint32_t period = capabilities >> 32;
    if ((uint32_t)capabilities != acpi_u32(table + 36) || !period || period > 100000000)
        return;
    acpi_flags |= ACPI_HPET;
    uint64_t config = hpet[2];
    /* Do not change timer routing or take over a legacy-replacement timer. */
    if (config & 2)
        return;
    if (!(config & 1)) {
        unsigned timers = ((capabilities >> 8) & 31) + 1;
        for (unsigned timer = 0; timer < timers; timer++)
            if (hpet[(0x100 + 0x20 * timer) / 8] & (1u << 2))
                return;
        hpet[2] = config | 1;
    }
    uint32_t first = (uint32_t)hpet[0xf0 / 8];
    for (unsigned i = 0; i < 10000; i++) {
        if ((uint32_t)hpet[0xf0 / 8] != first) {
            acpi_flags |= ACPI_COUNTER;
            serial_print("ACPI: HPET main counter advanced.\r\n");
            if (capabilities & (1u << 13)) {
                timer_use_hpet(&hpet[0xf0 / 8], period);
                serial_print("TIMER: HPET uptime active; PIT scheduler active.\r\n");
            }
            return;
        }
        __asm__ volatile ("pause");
    }
    if (!(config & 1))
        hpet[2] = config;
}

void platform_acpi_init(void)
{
    if (!acpi_request.response)
        return;

    const uint8_t *rsdp = acpi_request.response->address;
    if (!rsdp || !acpi_signature(rsdp, "RSD PTR ") || !acpi_checksum(rsdp, 20))
        return;

    const uint8_t *root = 0;
    unsigned stride = 4;
    if (rsdp[15] >= 2 && acpi_u32(rsdp + 20) == 36 && acpi_checksum(rsdp, 36)) {
        root = acpi_table(acpi_u64(rsdp + 24));
        if (root && acpi_signature(root, "XSDT"))
            stride = 8;
        else
            root = 0;
    }
    if (!root)
        root = acpi_table(acpi_u32(rsdp + 16));
    if (!root || !acpi_signature(root, stride == 8 ? "XSDT" : "RSDT"))
        return;

    unsigned length = acpi_u32(root + 4);
    if ((length - 36) % stride)
        return;
    acpi_status = "ACPI ROOT VALIDATED";
    serial_print("ACPI: root table validated.\r\n");

    const uint8_t *fadt=0, *dsdt=0;
    acpi_aml_block ssdts[ACPI_MAX_SSDTS];
    size_t ssdt_count=0;
    for (unsigned cursor = 36; cursor < length; cursor += stride) {
        uint64_t address = stride == 8 ? acpi_u64(root + cursor) : acpi_u32(root + cursor);
        const uint8_t *table = acpi_table(address);
        if (!table) {
            const uint8_t *signature=acpi_map(address,4);
            if(signature&&acpi_signature(signature,"SSDT"))ssdt_count=ACPI_MAX_SSDTS+1;
            continue;
        }
        unsigned size = acpi_u32(table + 4);
        if(acpi_signature(table,"MCFG")&&size>=44&&(size-44)%16==0){
            for(unsigned off=44;off<size;off+=16){
                const uint8_t *e=table+off;
                if(e[8]==0&&e[9]==0&&acpi_u32(e+12)==0)
                    pci_register_ecam(acpi_u64(e),e[10],e[11]);
            }
        }
        else if (!(acpi_flags & ACPI_FADT) && acpi_signature(table, "FACP") && size >= 116) {
            acpi_flags |= ACPI_FADT;
            uint64_t dsdt_addr=size>=148?acpi_u64(table+140):0;
            if(!dsdt_addr)dsdt_addr=acpi_u32(table+40);
            dsdt=acpi_table(dsdt_addr);
            if(dsdt&&!acpi_signature(dsdt,"DSDT"))dsdt=0;
            fadt=table;
        }
        else if (acpi_signature(table,"SSDT")) {
            if(ssdt_count<ACPI_MAX_SSDTS)
                ssdts[ssdt_count]=(acpi_aml_block){table+36,size-36};
            ssdt_count++;
        }
        else if (acpi_signature(table, "PCCT") && size >= 48)
            acpi_power_set_pcct(table,size);
        else if (!(acpi_flags & ACPI_MADT) && acpi_signature(table, "APIC") && size >= 44)
            acpi_scan_madt(table, size);
        else if (!(acpi_flags & ACPI_HPET) && acpi_signature(table, "HPET") && size >= 56)
            acpi_probe_hpet(table);
    }
    if(fadt)
        acpi_power_configure_tables(fadt,acpi_u32(fadt+4),dsdt,dsdt?acpi_u32(dsdt+4):0,
                                    ssdts,ssdt_count);
}

const char *platform_acpi_line(unsigned index)
{
    switch (index) {
        case 0: return acpi_status;
        case 1: return acpi_flags & ACPI_FADT ? "FADT VALIDATED" : "FADT UNAVAILABLE";
        case 2: return timer_uses_ioapic() ? "MADT VALIDATED - IOAPIC ROUTES PIT IRQ0" :
                       acpi_flags & ACPI_MADT ? "MADT VALIDATED - PIC STILL ACTIVE" : "MADT UNAVAILABLE";
        case 3: return timer_uses_hpet() ? "HPET UPTIME ACTIVE - PIT SCHEDULER" :
                       acpi_flags & ACPI_COUNTER ? "HPET COUNTER WORKING - PIT STILL ACTIVE" :
                       acpi_flags & ACPI_HPET ? "HPET COUNTER NOT ACTIVE" : "HPET UNAVAILABLE";
        case 4: return acpi_power_s5_available()?"ACPI STATIC S5 AVAILABLE":"ACPI S5 UNAVAILABLE";
        case 5: return acpi_power_reset_available()?"ACPI RESET REGISTER AVAILABLE":"ACPI RESET UNAVAILABLE";
        case 6: return acpi_power_aml_available()?"ACPI AML ROOT SUBSET LOADED":"ACPI AML UNSUPPORTED TABLE";
        case 7: return acpi_power_s1_available()?"ACPI S1 CONFIGURED - UNVERIFIED":"ACPI S1 UNAVAILABLE";
        default: return 0;
    }
}

unsigned platform_local_apics(void) { return acpi_local_apics; }
unsigned platform_ioapics(void) { return acpi_ioapics; }

volatile void *memory_acpi_nvs(uint64_t physical,unsigned bytes){
    const struct limine_memmap_response *map=memory_request.response;
    if(!map||!map->entries||!hhdm_offset||!physical||!bytes||physical>UINT64_MAX-hhdm_offset)return 0;
    for(uint64_t i=0;i<map->entry_count;i++){
        const struct limine_memmap_entry *e=map->entries[i];
        if(!e||e->type!=LIMINE_MEMMAP_ACPI_NVS||physical<e->base)continue;
        uint64_t offset=physical-e->base;
        if(offset<=e->length&&bytes<=e->length-offset)return (volatile void *)(hhdm_offset+physical);
    }
    return 0;
}
