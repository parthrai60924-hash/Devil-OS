#include "e1000.h"
#include "memory.h"
#include "mmio.h"
#include "timer.h"

enum {
    CTRL = 0x0000, ICR = 0x00c0, IMC = 0x00d8, RCTL = 0x0100, TCTL = 0x0400,
    TIPG = 0x0410, RDBAL = 0x2800, RDBAH = 0x2804, RDLEN = 0x2808, RDH = 0x2810,
    RDT = 0x2818, TDBAL = 0x3800, TDBAH = 0x3804, TDLEN = 0x3808, TDH = 0x3810,
    TDT = 0x3818, RAL = 0x5400, RAH = 0x5404, RING_SIZE = 8, MAX_FRAME = 1518,
    CTRL_RESET = 1 << 26, CTRL_LINK_UP = 1 << 6, DESC_DONE = 1, RX_END_OF_PACKET = 2
};

typedef struct {
    uint64_t address;
    uint16_t length;
    uint16_t checksum;
    uint8_t status;
    uint8_t errors;
    uint16_t special;
} receive_desc_t;

typedef struct {
    uint64_t address;
    uint16_t length;
    uint8_t checksum_offset;
    uint8_t command;
    uint8_t status;
    uint8_t checksum_start;
    uint16_t special;
} transmit_desc_t;

_Static_assert(sizeof(receive_desc_t) == 16, "E1000 RX descriptor layout");
_Static_assert(sizeof(transmit_desc_t) == 16, "E1000 TX descriptor layout");

static volatile uint32_t *regs;
static volatile receive_desc_t *rx;
static volatile transmit_desc_t *tx;
static volatile uint8_t *rx_buffers[RING_SIZE];
static volatile uint8_t *tx_buffer;
static uint8_t mac[6];
static unsigned rx_next, tx_next;
static int receiver_discarding;

static int wait_reset(void)
{
    uint64_t start = timer_get_ticks();
    for (unsigned i = 0; i < 5000000; i++) {
        if (!(regs[CTRL / 4] & CTRL_RESET))
            return 1;
        if (timer_get_ticks() - start >= 100)
            break;
        __asm__ volatile ("pause");
    }
    return 0;
}

int e1000_init(const pci_device_t *device)
{
    uint64_t bar = pci_mmio_bar0(device);
    regs = bar ? mmio_map_boot_window(bar, 0x6000) : 0;
    if (!regs)
        return 0;

    uint16_t original = pci_read_command(device);
    pci_write_command(device, (original | 2u) & ~4u);
    regs[IMC / 4] = UINT32_MAX;
    regs[CTRL / 4] |= CTRL_RESET;
    if (!wait_reset())
        goto failed;
    regs[IMC / 4] = UINT32_MAX;
    (void)regs[ICR / 4];

    uint32_t low = regs[RAL / 4];
    uint32_t high = regs[RAH / 4];
    if (!(high & 0x80000000u) || (low & 1u) || (!low && !(high & 0xffffu)))
        goto failed;
    for (unsigned i = 0; i < 4; i++)
        mac[i] = low >> (8 * i);
    mac[4] = high;
    mac[5] = high >> 8;

    uint64_t pages[RING_SIZE + 2];
    unsigned allocated = 0;
    while (allocated < RING_SIZE + 2) {
        uint64_t page = pmm_alloc_page();
        if (!page) {
            while (allocated)
                pmm_free_page(pages[--allocated]);
            goto failed;
        }
        pages[allocated++] = page;
    }

    uint64_t hhdm = memory_get_hhdm_offset();
    volatile uint32_t *ring = (volatile uint32_t *)(hhdm + pages[0]);
    for (unsigned i = 0; i < 1024; i++)
        ring[i] = 0;
    rx = (volatile receive_desc_t *)ring;
    tx = (volatile transmit_desc_t *)(ring + 64);
    tx_buffer = (volatile uint8_t *)(hhdm + pages[1]);
    for (unsigned i = 0; i < RING_SIZE; i++) {
        rx[i].address = pages[2 + i];
        rx_buffers[i] = (volatile uint8_t *)(hhdm + pages[2 + i]);
        tx[i].address = pages[1];
    }

    regs[RDBAL / 4] = (uint32_t)pages[0];
    regs[RDBAH / 4] = pages[0] >> 32;
    regs[RDLEN / 4] = RING_SIZE * sizeof(receive_desc_t);
    regs[RDH / 4] = 0;
    regs[RDT / 4] = RING_SIZE - 1;
    uint64_t tx_address = pages[0] + 256;
    regs[TDBAL / 4] = (uint32_t)tx_address;
    regs[TDBAH / 4] = tx_address >> 32;
    regs[TDLEN / 4] = RING_SIZE * sizeof(transmit_desc_t);
    regs[TDH / 4] = 0;
    regs[TDT / 4] = 0;
    regs[TIPG / 4] = 10 | (8 << 10) | (6 << 20);
    regs[CTRL / 4] |= CTRL_LINK_UP;
    pci_write_command(device, original | 6u);
    regs[TCTL / 4] = (1u << 1) | (1u << 3) | (0x10u << 4) | (0x40u << 12);
    regs[RCTL / 4] = (1u << 1) | (1u << 15) | (1u << 26);
    return 1;

failed:
    pci_write_command(device, original & ~4u);
    regs = 0;
    return 0;
}

const uint8_t *e1000_mac(void)
{
    return regs ? mac : 0;
}

int e1000_send(const uint8_t *data, unsigned length)
{
    if (!regs || length < 14 || length > MAX_FRAME)
        return 0;

    unsigned index = tx_next;
    /* The TX buffer is shared, so wait for the previous descriptor before reuse. */
    unsigned prior = (index + RING_SIZE - 1) % RING_SIZE;
    if (tx[prior].length && !(tx[prior].status & DESC_DONE))
        return 0;

    for (unsigned i = 0; i < length; i++)
        tx_buffer[i] = data[i];

    tx[index].length = length;
    tx[index].status = 0;
    tx[index].command = (1u << 0) | (1u << 1) | (1u << 3);
    tx_next = (index + 1) % RING_SIZE;
    regs[TDT / 4] = tx_next;
    return 1;
}

unsigned e1000_receive(uint8_t *data, unsigned capacity)
{
    if (!regs)
        return 0;

    unsigned index = rx_next;
    uint8_t status = rx[index].status;
    if (!(status & DESC_DONE))
        return 0;

    unsigned length = rx[index].length;
    int final = (status & RX_END_OF_PACKET) != 0;
    if (receiver_discarding || !final || rx[index].errors ||
        length < 14 || length > MAX_FRAME || length > capacity) {
        length = 0;
    } else {
        for (unsigned i = 0; i < length; i++)
            data[i] = rx_buffers[index][i];
    }

    receiver_discarding = !final;
    rx[index].status = 0;
    regs[RDT / 4] = index;
    rx_next = (index + 1) % RING_SIZE;
    return length;
}
