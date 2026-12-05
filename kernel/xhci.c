#include <stdint.h>

#include "memory.h"
#include "mmio.h"
#include "pci.h"
#include "serial.h"
#include "timer.h"
#include "xhci.h"

enum {
    MMIO_LENGTH = 65536,
    USB_COMMAND = 0, USB_STATUS = 4, PAGE_SIZES = 8,
    COMMAND_RING = 0x18, DCBAAP = 0x30, CONFIG = 0x38,
    PORT_BASE = 0x400, PORT_STRIDE = 16,
    RUN = 1, RESET = 2, HALTED = 1, NOT_READY = 1 << 11,
    DMA_COMMAND_RING = 0x100, DMA_EVENT_RING = 0x200, DMA_ERST = 0x400,
    RING_SIZE = 16
};

static volatile uint32_t *operational;
static unsigned ports;
static const char *status = "NO XHCI CONTROLLER";

static void write_address(volatile uint32_t *base, unsigned offset, uint64_t address)
{
    base[offset / 4] = (uint32_t)address;
    base[offset / 4 + 1] = address >> 32;
}

static int wait_bits(volatile uint32_t *reg, uint32_t mask, uint32_t expected)
{
    uint64_t first = timer_get_ticks();
    for (unsigned i = 0; i < 5000000; i++) {
        if ((*reg & mask) == expected)
            return 1;
        if (timer_get_ticks() - first >= 100)
            break;
        __asm__ volatile ("pause");
    }
    return 0;
}

static int firmware_released(volatile uint32_t *base)
{
    unsigned capability = (base[0x10 / 4] >> 16) * 4;
    while (capability) {
        if (capability >= MMIO_LENGTH)
            return 0;
        uint32_t header = base[capability / 4];
        if ((header & 255) == 1 && (header & (1u << 16)))
            return 0;
        unsigned next = ((header >> 8) & 255) * 4;
        if (!next)
            break;
        capability += next;
    }
    return 1;
}

static const pci_device_t *find_xhci(void)
{
    for (unsigned i = 0; i < pci_device_count(); i++) {
        const pci_device_t *device = pci_device_get(i);
        if (device->class_code == 0x0c && device->subclass == 3 && device->interface == 0x30)
            return device;
    }
    return 0;
}

static const char *start_controller(const pci_device_t *device, volatile uint32_t *base,
                                    int *ownership_taken)
{
    uint32_t cap = base[0];
    unsigned length = cap & 255;
    unsigned max_slots = base[1] & 255;
    unsigned max_ports = base[1] >> 24;
    unsigned doorbell = base[0x14 / 4] & ~3u;
    unsigned runtime = base[0x18 / 4] & ~31u;
    if (cap == UINT32_MAX || length < 0x20 || length % 4 || !max_slots ||
        !max_ports || doorbell < 0x20 || doorbell > MMIO_LENGTH - 4 ||
        runtime < 0x20 || runtime > MMIO_LENGTH - 0x40)
        return "XHCI CAPABILITIES UNAVAILABLE";

    if (!firmware_released(base))
        return "XHCI FIRMWARE STILL OWNS CONTROLLER";

    volatile uint32_t *op = base + length / 4;
    if (!wait_bits(&op[USB_STATUS / 4], NOT_READY, 0))
        return "XHCI CONTROLLER NOT READY";
    *ownership_taken = 1;
    op[USB_COMMAND / 4] &= ~RUN;
    if (!wait_bits(&op[USB_STATUS / 4], HALTED, HALTED))
        return "XHCI HALT TIMED OUT";
    op[USB_COMMAND / 4] = RESET;
    if (!wait_bits(&op[USB_COMMAND / 4], RESET, 0) ||
        !wait_bits(&op[USB_STATUS / 4], NOT_READY, 0))
        return "XHCI RESET TIMED OUT";
    serial_print("USB: xHCI controller reset completed.\r\n");

    if (!(op[PAGE_SIZES / 4] & 1) || (base[2] & 0xfbe00000u))
        return "XHCI PAGE SIZE OR SCRATCHPADS UNSUPPORTED";

    /* The existing physical allocator returns a 4 KiB aligned, low DMA page.
     * This page contains the DCBAA and the initial command and event rings. */
    uint64_t dma = pmm_alloc_page();
    if (!dma)
        return "XHCI DMA PAGE UNAVAILABLE";
    volatile uint32_t *page = (volatile uint32_t *)(memory_get_hhdm_offset() + dma);
    for (unsigned i = 0; i < 1024; i++)
        page[i] = 0;

    volatile uint32_t *cmd = page + DMA_COMMAND_RING / 4;
    volatile uint32_t *event = page + DMA_EVENT_RING / 4;
    volatile uint32_t *erst = page + DMA_ERST / 4;
    volatile uint32_t *interrupter = base + (runtime + 0x20) / 4;
    write_address(erst, 0, dma + DMA_EVENT_RING);
    erst[2] = RING_SIZE;
    interrupter[8 / 4] = 1;
    write_address(interrupter, 0x18, dma + DMA_EVENT_RING);
    write_address(interrupter, 0x10, dma + DMA_ERST);
    op[CONFIG / 4] = 1;
    write_address(op, DCBAAP, dma);
    write_address(op, COMMAND_RING, (dma + DMA_COMMAND_RING) | 1u);

    /* No Op Command TRB. A successful completion proves the controller
     * fetched the command through DMA and posted to the event ring. */
    cmd[3] = (23u << 10) | 1u;
    pci_write_command(device, pci_read_command(device) | 6u);
    op[USB_COMMAND / 4] = RUN;
    if (!wait_bits(&op[USB_STATUS / 4], HALTED, 0))
        goto failed;
    base[doorbell / 4] = 0;
    if (!wait_bits(&event[3], 1, 1) ||
        ((event[3] >> 10) & 63u) != 33 ||
        (event[2] >> 24) != 1 ||
        (((uint64_t)event[1] << 32) | (event[0] & ~15u)) != dma + DMA_COMMAND_RING)
        goto failed;

    write_address(interrupter, 0x18, (dma + DMA_EVENT_RING + 16) | 8u);
    operational = op;
    ports = max_ports;
    serial_print("USB: xHCI DMA command completed successfully.\r\n");
    return "XHCI RUNNING - ROOT PORT STATUS AVAILABLE";

failed:
    op[USB_COMMAND / 4] = 0;
    if (wait_bits(&op[USB_STATUS / 4], HALTED, HALTED))
        pmm_free_page(dma);
    return "XHCI COMMAND RING FAILED";
}

static void log_connections(void)
{
    static const char digits[] = "0123456789";
    unsigned connected = 0;
    for (unsigned i = 0; i < ports; i++)
        connected += xhci_port_connected(i);

    char count[4];
    unsigned cursor = 0;
    if (connected >= 100)
        count[cursor++] = digits[connected / 100];
    if (connected >= 10)
        count[cursor++] = digits[(connected / 10) % 10];
    count[cursor++] = digits[connected % 10];
    count[cursor] = 0;

    serial_print("USB: Connected root ports: ");
    serial_print(count);
    serial_print("\r\n");
}

void xhci_init(int enabled)
{
    const pci_device_t *device = find_xhci();
    if (!device)
        return;

    if (!enabled) {
        status = "XHCI FOUND - SELECT USB TEST AT BOOT";
        serial_print("USB: xHCI available through USB Test boot entry.\r\n");
        return;
    }

    uint64_t address = pci_mmio_bar0(device);
    volatile uint32_t *base = address ? mmio_map_boot_window(address, MMIO_LENGTH) : 0;
    if (!base) {
        status = "XHCI MMIO UNAVAILABLE";
    } else {
        uint16_t original = pci_read_command(device);
        int ownership_taken = 0;
        pci_write_command(device, original | 2u);
        status = start_controller(device, base, &ownership_taken);
        if (!operational)
            pci_write_command(device, ownership_taken ? (original & ~4u) : original);
    }
    serial_print("USB: ");
    serial_print(status);
    serial_print("\r\n");
    if (operational)
        log_connections();
}

const char *xhci_status(void)
{
    return status;
}

unsigned xhci_port_count(void)
{
    return ports;
}

int xhci_port_connected(unsigned port)
{
    return port < ports && (operational[(PORT_BASE + port * PORT_STRIDE) / 4] & 1);
}
