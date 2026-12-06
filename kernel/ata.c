#include <stdint.h>
#include "ata.h"
#include "serial.h"
#include "memory.h"
#include "mmio.h"
#include "pci.h"
#include "timer.h"

#define ATA_DATA       0x1F0
#define ATA_ERROR      0x1F1
#define ATA_SECTOR_CNT 0x1F2
#define ATA_LBA_LOW    0x1F3
#define ATA_LBA_MID    0x1F4
#define ATA_LBA_HIGH   0x1F5
#define ATA_DRIVE      0x1F6
#define ATA_STATUS     0x1F7
#define ATA_COMMAND    0x1F7
#define ATA_ALT_STATUS 0x3F6
#define ATA_CONTROL    0x3F6

#define ATA_CMD_IDENTIFY 0xEC
#define ATA_CMD_READ     0x20
#define ATA_CMD_WRITE    0x30
#define ATA_CMD_FLUSH    0xE7

#define ATA_BSY  0x80
#define ATA_DRQ  0x08
#define ATA_ERR  0x01
#define ATA_DF   0x20

#define ATA_TIMEOUT 1000000U

static int device_present;
static uint32_t sector_count;
static char model[41];

static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline uint16_t inw(uint16_t port)
{
    uint16_t value;
    __asm__ volatile ("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outw(uint16_t port, uint16_t value)
{
    __asm__ volatile ("outw %0, %1" : : "a"(value), "Nd"(port));
}

static void ata_delay(void)
{
    for (int i = 0; i < 4; i++)
        (void)inb(ATA_ALT_STATUS);
}

static int wait_not_busy(void)
{
    uint32_t timeout = ATA_TIMEOUT;

    while (timeout--) {
        uint8_t status = inb(ATA_STATUS);

        if (status == 0)
            return 0;

        if (!(status & ATA_BSY))
            return !(status & (ATA_ERR | ATA_DF));
    }

    return 0;
}

static int wait_data_ready(void)
{
    uint32_t timeout = ATA_TIMEOUT;

    while (timeout--) {
        uint8_t status = inb(ATA_STATUS);

        if (status == 0)
            return 0;

        if (status & (ATA_ERR | ATA_DF))
            return 0;

        if (!(status & ATA_BSY) && (status & ATA_DRQ))
            return 1;
    }

    return 0;
}

static void read_identify_data(uint16_t *buffer)
{
    for (int i = 0; i < 256; i++)
        buffer[i] = inw(ATA_DATA);
}

static void extract_model(const uint16_t *identify)
{
    for (int i = 0; i < 20; i++) {
        model[i * 2] = (char)(identify[27 + i] >> 8);
        model[i * 2 + 1] = (char)(identify[27 + i] & 0xFF);
    }

    model[40] = '\0';

    for (int i = 39; i >= 0; i--) {
        if (model[i] == ' ' || model[i] == '\0')
            model[i] = '\0';
        else
            break;
    }
}

int ata_init(void)
{
    uint16_t identify[256];

    device_present = 0;
    sector_count = 0;
    model[0] = '\0';

    serial_print("ATA: Checking primary master...\r\n");

    outb(ATA_DRIVE, 0xA0);
    ata_delay();

    outb(ATA_SECTOR_CNT, 0);
    outb(ATA_LBA_LOW, 0);
    outb(ATA_LBA_MID, 0);
    outb(ATA_LBA_HIGH, 0);
    outb(ATA_COMMAND, ATA_CMD_IDENTIFY);

    uint8_t status = inb(ATA_STATUS);

    if (status == 0) {
        serial_print("ATA: No primary master detected.\r\n");
        return 0;
    }

    if (!wait_data_ready()) {
        serial_print("ATA: IDENTIFY failed or device absent.\r\n");
        return 0;
    }

    read_identify_data(identify);

    sector_count =
        (uint32_t)identify[60] |
        ((uint32_t)identify[61] << 16);

    extract_model(identify);

    if (sector_count == 0) {
        serial_print("ATA: Device has no LBA28 sectors.\r\n");
        return 0;
    }

    device_present = 1;

    serial_print("ATA: Primary master detected.\r\n");
    serial_print("ATA MODEL: ");
    serial_print(model);
    serial_print("\r\nATA SECTORS: ");

    char number[16];
    uint32_t value = sector_count;
    int position = 0;

    if (value == 0)
        number[position++] = '0';

    while (value > 0 && position < 15) {
        number[position++] = (char)('0' + value % 10);
        value /= 10;
    }

    for (int i = 0; i < position / 2; i++) {
        char temp = number[i];
        number[i] = number[position - 1 - i];
        number[position - 1 - i] = temp;
    }

    number[position] = '\0';
    serial_print(number);
    serial_print("\r\n");

    return 1;
}

int ata_is_present(void)
{
    return device_present;
}

const char *ata_get_model(void)
{
    return device_present ? model : "NO ATA DEVICE";
}

uint32_t ata_get_sector_count(void)
{
    return sector_count;
}

int ata_read_sector(uint32_t lba, uint16_t *buffer)
{
    if (!device_present || !buffer ||
        lba >= sector_count || lba > 0x0FFFFFFF)
        return 0;

    if (!wait_not_busy())
        return 0;

    outb(ATA_DRIVE, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
    ata_delay();

    outb(ATA_SECTOR_CNT, 1);
    outb(ATA_LBA_LOW, (uint8_t)lba);
    outb(ATA_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_LBA_HIGH, (uint8_t)(lba >> 16));
    outb(ATA_COMMAND, ATA_CMD_READ);

    if (!wait_data_ready())
        return 0;

    for (int i = 0; i < 256; i++)
        buffer[i] = inw(ATA_DATA);

    return 1;
}

int ata_write_sector(uint32_t lba, const uint16_t *buffer)
{
    if (!device_present || !buffer ||
        lba >= sector_count || lba > 0x0FFFFFFF)
        return 0;

    if (!wait_not_busy())
        return 0;

    outb(ATA_DRIVE, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
    ata_delay();

    outb(ATA_SECTOR_CNT, 1);
    outb(ATA_LBA_LOW, (uint8_t)lba);
    outb(ATA_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_LBA_HIGH, (uint8_t)(lba >> 16));
    outb(ATA_COMMAND, ATA_CMD_WRITE);

    if (!wait_data_ready())
        return 0;

    for (int i = 0; i < 256; i++)
        outw(ATA_DATA, buffer[i]);

    if (!wait_not_busy())
        return 0;

    outb(ATA_COMMAND, ATA_CMD_FLUSH);
    ata_delay();

    return wait_not_busy();
}

/* AHCI diagnostic path. The filesystem continues to use legacy ATA. */

enum {
    AHCI_CAP2 = 9, AHCI_BOHC = 10, AHCI_PORTS = 3,
    AHCI_CMD = 6, AHCI_TFD = 8, AHCI_SIG = 9, AHCI_SSTS = 10,
    AHCI_SACT = 13, AHCI_CI = 14, AHCI_IS = 4
};

static int ahci_wait(volatile uint32_t *reg, uint32_t mask)
{
    uint64_t start = timer_get_ticks();
    for (unsigned i = 0; i < 5000000; i++) {
        if (!(*reg & mask))
            return 1;
        if (timer_get_ticks() - start >= 100)
            break;
        __asm__ volatile ("pause");
    }
    return 0;
}

/* Deliberately restricted to a marked, disposable 64 MiB test image.
 * Validate the complete first sector before issuing any write. */
static int write_fixture(const volatile uint8_t *data,uint64_t capacity,uint32_t lba){
    static const char marker[]="DEVIL-OS-DISPOSABLE-WRITE-TEST-V1";
    if(capacity!=131072||lba==0||lba>=capacity)return 0;
    for(unsigned i=0;i<512;i++){
        uint8_t expected=i<sizeof(marker)-1?(uint8_t)marker[i]:0;
        if(data[i]!=expected)return 0;
    }
    return 1;
}

static int ahci_transfer(volatile uint32_t *port, volatile uint32_t *page,
                         uint64_t physical, uint8_t command, uint32_t lba)
{
    if (!ahci_wait(&port[AHCI_TFD], 0x88))
        return 0;

    volatile uint32_t *table = page + 320;
    for (unsigned i = 0; i < 36; i++)
        table[i] = 0;
    unsigned bytes=command==0xea?0:512;
    page[0] = 5 | (bytes?1u<<16:0) | (command==0x35?1u<<6:0);
    page[1] = 0;
    page[2] = (uint32_t)(physical + 1280);
    page[3] = (physical + 1280) >> 32;
    table[0] = 0x8027u | ((uint32_t)command << 16);
    if (command == 0x25 || command == 0x35) {
        table[1] = (1u << 30) | (lba & 0xffffffu);
        table[2] = lba >> 24;
        table[3] = 1;       /* Read one logical sector. */
    }
    table[32] = (uint32_t)(physical + 2048);
    table[33] = (physical + 2048) >> 32;
    table[35] = 511;
    port[AHCI_IS] = UINT32_MAX;
    __asm__ volatile("mfence" ::: "memory");
    port[AHCI_CI] = 1;
    return ahci_wait(&port[AHCI_CI], 1) && !(port[AHCI_IS] & (1u << 30)) &&
           !(port[AHCI_TFD] & 1u) && page[1] == bytes;
}

static int ahci_read_diagnostic(volatile uint32_t *port, uint32_t lba, uint16_t *out, uint32_t *checksum, uint64_t *size, const uint16_t *input)
{
    uint32_t command = port[AHCI_CMD];
    if (port[AHCI_CI] || port[AHCI_SACT] || (port[AHCI_TFD] & 0x88))
        return 0;

    uint64_t physical = pmm_alloc_page();
    if (!physical)
        return 0;

    volatile uint32_t *page = (volatile uint32_t *)(memory_get_hhdm_offset() + physical);
    for (unsigned i = 0; i < 1024; i++)
        page[i] = 0;

    port[AHCI_CMD] = command & ~1u;
    if (!ahci_wait(&port[AHCI_CMD], 1u << 15))
        goto fail_before_dma;
    port[AHCI_CMD] &= ~(1u << 4);
    if (!ahci_wait(&port[AHCI_CMD], 1u << 14))
        goto fail_before_dma;

    uint32_t saved[4];
    for (unsigned i = 0; i < 4; i++)
        saved[i] = port[i];

    port[0] = (uint32_t)physical;
    port[1] = physical >> 32;
    port[2] = (uint32_t)(physical + 1024);
    port[3] = (physical + 1024) >> 32;
    port[AHCI_CMD] |= 1u << 4;
    port[AHCI_CMD] |= 1u;
    uint32_t interrupts = port[5];
    port[5] = 0; /* Poll command completion. */
    int ok = ahci_transfer(port, page, physical, 0xec, 0);
    uint64_t capacity=0;
    if (ok) {
        volatile uint16_t *identify = (volatile uint16_t *)(page + 512);
        capacity = (uint64_t)identify[100] | (uint64_t)identify[101]<<16 | (uint64_t)identify[102]<<32 | (uint64_t)identify[103]<<48;
        ok = (identify[83] & (1u << 10)) != 0 && lba < capacity;
        if ((identify[106] & 0xd000u) == 0x5000u)
            ok = ok && identify[117] == 256 && identify[118] == 0;
    }
    if(ok && input){
        volatile uint8_t *bytes=(volatile uint8_t *)(page+512);
        ok=ahci_transfer(port,page,physical,0x25,0)&&write_fixture(bytes,capacity,lba);
        if(ok){
            for(unsigned i=0;i<256;i++){bytes[2*i]=(uint8_t)input[i];bytes[2*i+1]=(uint8_t)(input[i]>>8);}
            ok=ahci_transfer(port,page,physical,0x35,lba)&&ahci_transfer(port,page,physical,0xea,0);
        }
    }else if (ok && !size)
        ok = ahci_transfer(port, page, physical, 0x25, lba);
    if (ok && !size && !input) {
        volatile uint8_t *bytes = (volatile uint8_t *)(page + 512);
        uint32_t sum = 0;
        for (unsigned i = 0; i < 512; i++)
            sum += bytes[i];
        if (checksum) *checksum = sum;
        if (out) for (unsigned i=0;i<256;i++) out[i]=(uint16_t)bytes[2*i]|(uint16_t)bytes[2*i+1]<<8;
    }

    port[AHCI_CMD] &= ~1u;
    if (!ahci_wait(&port[AHCI_CMD], 1u << 15))
        return 0; /* DMA may still own the page. */
    port[AHCI_CMD] &= ~(1u << 4);
    if (!ahci_wait(&port[AHCI_CMD], 1u << 14) || port[AHCI_CI])
        return 0;
    for (unsigned i = 0; i < 4; i++)
        port[i] = saved[i];
    port[5] = interrupts;
    port[AHCI_CMD] = command;
    pmm_free_page(physical);
    if (ok && size) *size=capacity;
    return ok;

fail_before_dma:
    port[AHCI_CMD] = command;
    pmm_free_page(physical);
    return 0;
}

static int ahci_read(uint32_t lba, uint16_t *out, uint32_t *checksum, uint64_t *size, const uint16_t *input)
{
    static volatile uint32_t *controller;
    if (!controller) {
        for (unsigned i = 0; i < pci_device_count(); i++) {
            const pci_device_t *device = pci_device_get(i);
            if (device->class_code != 1 || device->subclass != 6 || device->interface != 1)
                continue;
            uint64_t bar = pci_mmio_bar(device, 5);
            if (!bar || !memory_get_hhdm_offset())
                continue;
            controller = mmio_map_boot_window(bar, 0x2000);
            if (!controller)
                continue;
            pci_write_command(device, pci_read_command(device) | 6u);
            break;
        }
    }
    if (!controller || ((controller[AHCI_CAP2] & 1) && (controller[AHCI_BOHC] & 0x11)))
        return 0;

    controller[1] |= 1u << 31; /* AHCI enable. */
    uint32_t ports = controller[AHCI_PORTS];
    for (unsigned i = 0; i < 32; i++) {
        if (!(ports & (1u << i)))
            continue;
        volatile uint32_t *port = controller + 64 + 32 * i;
        if ((port[AHCI_SSTS] & 0xf) == 3 && port[AHCI_SIG] == 0x101)
            return ahci_read_diagnostic(port, lba, out, checksum, size, input);
    }
    return 0;
}

/* Read-only diagnostic for a transitional PCI VirtIO block device. */
enum {
    VIRTIO_FEATURES = 4, VIRTIO_QUEUE_PFN = 8, VIRTIO_QUEUE_SIZE = 12,
    VIRTIO_QUEUE_SELECT = 14, VIRTIO_QUEUE_NOTIFY = 16, VIRTIO_STATUS = 18,
    VIRTIO_BLOCK_CAPACITY = 20, VIRTIO_PAGE = 4096,
    VIRTIO_ACK = 1, VIRTIO_DRIVER = 2, VIRTIO_DRIVER_OK = 4,
    VIRTIO_NEXT = 1, VIRTIO_DEVICE_WRITES = 2
};

typedef struct {
    uint64_t address;
    uint32_t length;
    uint16_t flags;
    uint16_t next;
} virtio_descriptor_t;

static void virtio_out32(uint16_t port, uint32_t value)
{
    __asm__ volatile ("outl %0, %1" : : "a"(value), "Nd"(port) : "memory");
}

static uint32_t virtio_in32(uint16_t port)
{
    uint32_t value;
    __asm__ volatile ("inl %1, %0" : "=a"(value) : "Nd"(port) : "memory");
    return value;
}

static int virtio_wait_reset(uint16_t port)
{
    uint64_t start = timer_get_ticks();
    for (unsigned poll = 0; poll < 1000000; poll++) {
        if (inb(port + VIRTIO_STATUS) == 0)
            return 1;
        if (timer_get_ticks() - start >= 100)
            break;
        __asm__ volatile ("pause");
    }
    return 0;
}

int ata_virtio_test(uint32_t *checksum)
{
    const pci_device_t *device = 0;
    for (unsigned i = 0; i < pci_device_count(); i++) {
        const pci_device_t *candidate = pci_device_get(i);
        if (candidate->vendor_id == 0x1af4 && candidate->device_id == 0x1001) {
            device = candidate;
            break;
        }
    }
    uint16_t port = device ? pci_io_bar0(device) : 0;
    if (!checksum || !port || port > 0xffe0)
        return 0;

    uint16_t pci_command = pci_read_command(device);
    pci_write_command(device, pci_command | 1u | 4u | 0x400u);
    uint64_t physical = 0;
    unsigned pages = 0;
    int ok = 0;
    outb(port + VIRTIO_STATUS, 0);
    if (!virtio_wait_reset(port))
        goto restore;
    outb(port + VIRTIO_STATUS, VIRTIO_ACK);
    outb(port + VIRTIO_STATUS, VIRTIO_ACK | VIRTIO_DRIVER);
    virtio_out32(port + VIRTIO_FEATURES, 0);
    outw(port + VIRTIO_QUEUE_SELECT, 0);
    unsigned count = inw(port + VIRTIO_QUEUE_SIZE);
    if (count < 4 || count > 256 || (count & (count - 1)) ||
        (!virtio_in32(port + VIRTIO_BLOCK_CAPACITY) &&
         !virtio_in32(port + VIRTIO_BLOCK_CAPACITY + 4)))
        goto reset;

    unsigned avail_offset = sizeof(virtio_descriptor_t) * count;
    unsigned used_offset = (avail_offset + 6 + 2 * count + VIRTIO_PAGE - 1) & ~(VIRTIO_PAGE - 1);
    unsigned request_offset = (used_offset + 6 + 8 * count + 15) & ~15u;
    unsigned status_offset = request_offset + 16 + 512;
    pages = (status_offset + VIRTIO_PAGE) / VIRTIO_PAGE;
    physical = pmm_alloc_contiguous(pages);
    if (!physical)
        goto reset;

    volatile uint8_t *memory = (volatile uint8_t *)(memory_get_hhdm_offset() + physical);
    for (unsigned i = 0; i < pages * VIRTIO_PAGE; i++)
        memory[i] = 0;
    volatile virtio_descriptor_t *desc = (volatile virtio_descriptor_t *)memory;
    volatile uint16_t *avail = (volatile uint16_t *)(memory + avail_offset);
    volatile uint16_t *used = (volatile uint16_t *)(memory + used_offset);
    volatile uint32_t *completion = (volatile uint32_t *)(memory + used_offset + 4);

    /* A zeroed block request header means read sector zero. */
    desc[0] = (virtio_descriptor_t){physical + request_offset, 16, VIRTIO_NEXT, 1};
    desc[1] = (virtio_descriptor_t){physical + request_offset + 16, 512, VIRTIO_NEXT | VIRTIO_DEVICE_WRITES, 2};
    desc[2] = (virtio_descriptor_t){physical + status_offset, 1, VIRTIO_DEVICE_WRITES, 0};
    memory[status_offset] = 0xff;
    avail[0] = 1; /* Poll completions without queue interrupts. */
    __asm__ volatile ("mfence" ::: "memory");
    virtio_out32(port + VIRTIO_QUEUE_PFN, (uint32_t)(physical / VIRTIO_PAGE));
    outb(port + VIRTIO_STATUS, VIRTIO_ACK | VIRTIO_DRIVER | VIRTIO_DRIVER_OK);
    avail[1] = 1; /* Ring entry zero already points to descriptor zero. */
    __asm__ volatile ("mfence" ::: "memory");
    outw(port + VIRTIO_QUEUE_NOTIFY, 0);

    uint64_t start = timer_get_ticks();
    for (unsigned poll = 0; poll < 5000000 && used[1] == 0; poll++) {
        if (timer_get_ticks() - start >= 100)
            break;
        __asm__ volatile ("pause");
    }
    __asm__ volatile ("lfence" ::: "memory");
    if (used[1] == 1 && completion[0] == 0 && completion[1] == 513 &&
        memory[status_offset] == 0) {
        uint32_t sum = 0;
        for (unsigned i = 0; i < 512; i++)
            sum += memory[request_offset + 16 + i];
        *checksum = sum;
        ok = 1;
    }

reset:
    outb(port + VIRTIO_STATUS, 0);
    if (!virtio_wait_reset(port)) {
        /* Keep the DMA allocation reserved if the device could still own it. */
        pci_write_command(device, pci_command & ~4u);
        return 0;
    }
    for (unsigned i = 0; physical && i < pages; i++)
        pmm_free_page(physical + i * VIRTIO_PAGE);
restore:
    pci_write_command(device, pci_command);
    return ok;
}

/* Polling NVMe diagnostic. The filesystem still uses the boot IDE disk. */
enum {
    NVME_PAGE_SIZE = 4096, NVME_DMA_PAGES = 5, NVME_QUEUE_ENTRIES = 4,
    NVME_CC = 0x14, NVME_CSTS = 0x1c, NVME_AQA = 0x24,
    NVME_ASQ = 0x28, NVME_ACQ = 0x30, NVME_DOORBELLS = 0x1000,
    NVME_ENABLE = 1, NVME_READY = 1, NVME_FATAL = 2,
    NVME_IDENTIFY = 6, NVME_CREATE_CQ = 5, NVME_CREATE_SQ = 1,
    NVME_READ = 2, NVME_NAMESPACE = 1
};

typedef struct {
    volatile uint32_t *submissions;
    volatile uint32_t *completions;
    volatile uint32_t *submit_doorbell;
    volatile uint32_t *complete_doorbell;
    unsigned tail;
    unsigned head;
    unsigned phase;
} nvme_queue_t;

static int nvme_wait_ready(volatile uint32_t *regs, int ready, uint64_t timeout)
{
    uint64_t first = timer_get_ticks();
    unsigned spins=10000000;
    do {
        uint32_t status = regs[NVME_CSTS / 4];
        if (status == UINT32_MAX || (ready && (status & NVME_FATAL)))
            return 0;
        if ((status & NVME_READY) == (unsigned)ready)
            return 1;
        __asm__ volatile ("pause");
    } while (--spins && timer_get_ticks() - first < timeout);
    return 0;
}

static int nvme_command(nvme_queue_t *queue, unsigned opcode, uint32_t namespace_id,
                        uint64_t buffer, uint32_t cdw10, uint32_t cdw11)
{
    volatile uint32_t *submission = queue->submissions + queue->tail * 16;
    unsigned command_id = queue->tail + 1;
    for (unsigned i = 0; i < 16; i++)
        submission[i] = 0;
    submission[0] = command_id << 16 | opcode;
    submission[1] = namespace_id;
    submission[6] = (uint32_t)buffer;
    submission[7] = buffer >> 32;
    submission[10] = cdw10;
    submission[11] = cdw11;

    queue->tail = (queue->tail + 1) % NVME_QUEUE_ENTRIES;
    __asm__ volatile ("mfence" ::: "memory");
    *queue->submit_doorbell = queue->tail;

    uint64_t first = timer_get_ticks();
    volatile uint32_t *completion = queue->completions + queue->head * 4;
    unsigned spins=10000000;
    do {
        uint32_t status = completion[3];
        if (((status >> 16) & 1) == queue->phase) {
            __asm__ volatile ("lfence" ::: "memory");
            queue->head = (queue->head + 1) % NVME_QUEUE_ENTRIES;
            if (!queue->head)
                queue->phase ^= 1;
            *queue->complete_doorbell = queue->head;
            return (status & 0xffff) == command_id && !(status & 0x1ffe0000u);
        }
        __asm__ volatile ("pause");
    } while (--spins && timer_get_ticks() - first < 200);
    return 0;
}

static int nvme_read(uint32_t lba, uint16_t *out, uint32_t *checksum, uint64_t *size, const uint16_t *input)
{
    static const pci_device_t *controller;
    static volatile uint32_t *regs;
    static int failed_reset;
    if ((!checksum && !out && !size && !input) || failed_reset)
        return 0;

    if (!regs) {
        for (unsigned i = 0; i < pci_device_count(); i++) {
            const pci_device_t *device = pci_device_get(i);
            if (device->class_code == 1 && device->subclass == 8 && device->interface == 2) {
                controller = device;
                break;
            }
        }
        uint64_t bar = controller ? pci_mmio_bar0(controller) : 0;
        if (bar)
            regs = mmio_map_boot_window(bar, 8192);
        if (!regs)
            return 0;
    }

    uint16_t pci_command = pci_read_command(controller);
    pci_write_command(controller, pci_command | 2u | 4u | 0x400u);
    uint32_t cap_low = regs[0], cap_high = regs[1];
    unsigned stride = cap_high & 15;
    uint64_t reset_ticks = ((cap_low >> 24) + 1) * 50;
    uint64_t dma = 0;
    int ok = 0;
    /* NVM commands, 4 KiB controller pages, and four queue entries. */
    if ((cap_low & 0xffff) < NVME_QUEUE_ENTRIES - 1 ||
        !(cap_high & (1u << 5)) || (cap_high & 0x000f0000u) || stride > 8)
        goto restore;

    regs[NVME_CC / 4] &= ~NVME_ENABLE;
    if (!nvme_wait_ready(regs, 0, reset_ticks))
        goto unsafe;

    dma = pmm_alloc_contiguous(NVME_DMA_PAGES);
    if (!dma)
        goto restore;

    volatile uint32_t *pages = (volatile uint32_t *)(memory_get_hhdm_offset() + dma);
    for (unsigned i = 0; i < NVME_DMA_PAGES * NVME_PAGE_SIZE / 4; i++)
        pages[i] = 0;
    unsigned page_words = NVME_PAGE_SIZE / 4;
    uint64_t admin_completion = dma + NVME_PAGE_SIZE;
    uint64_t io_submission = dma + 2 * NVME_PAGE_SIZE;
    uint64_t io_completion = dma + 3 * NVME_PAGE_SIZE;
    uint64_t buffer = dma + 4 * NVME_PAGE_SIZE;
    volatile uint32_t *doorbell = regs + NVME_DOORBELLS / 4;
    unsigned doorbell_step = 1u << stride;
    nvme_queue_t admin = {pages, pages + page_words,
                          doorbell, doorbell + doorbell_step, 0, 0, 1};
    nvme_queue_t io = {pages + 2 * page_words, pages + 3 * page_words,
                       doorbell + 2 * doorbell_step, doorbell + 3 * doorbell_step, 0, 0, 1};

    regs[NVME_AQA / 4] = ((NVME_QUEUE_ENTRIES - 1) << 16) | (NVME_QUEUE_ENTRIES - 1);
    regs[NVME_ASQ / 4] = (uint32_t)dma;
    regs[NVME_ASQ / 4 + 1] = dma >> 32;
    regs[NVME_ACQ / 4] = (uint32_t)admin_completion;
    regs[NVME_ACQ / 4 + 1] = admin_completion >> 32;
    __asm__ volatile ("mfence" ::: "memory");
    regs[NVME_CC / 4] = (4u << 20) | (6u << 16) | NVME_ENABLE;

    if (!nvme_wait_ready(regs, 1, reset_ticks) ||
        !nvme_command(&admin, NVME_IDENTIFY, NVME_NAMESPACE, buffer, 0, 0))
        goto reset;

    volatile uint8_t *data = (volatile uint8_t *)(pages + 4 * page_words);
    uint64_t capacity=(uint64_t)pages[4 * page_words] | (uint64_t)pages[4 * page_words + 1]<<32;
    unsigned format = (data[26] & 15) | ((data[26] >> 1) & 0x30);
    unsigned descriptor = 128 + 4 * format;
    unsigned block_shift = data[descriptor + 2];
    if (!(pages[4 * page_words] || pages[4 * page_words + 1]) ||
        format > data[25] || data[descriptor] || data[descriptor + 1] ||
        (data[29] & 7) || block_shift != 9 || (uint64_t)lba >= ((uint64_t)pages[4 * page_words] | (uint64_t)pages[4 * page_words + 1]<<32))
        goto reset;

    if(size){*size=capacity;ok=1;goto reset;}
    uint32_t queue_options = ((NVME_QUEUE_ENTRIES - 1) << 16) | 1;
    if (!nvme_command(&admin, NVME_CREATE_CQ, 0, io_completion, queue_options, 1) ||
        !nvme_command(&admin, NVME_CREATE_SQ, 0, io_submission, queue_options, (1u << 16) | 1) ||
        !nvme_command(&io, NVME_READ, NVME_NAMESPACE, buffer, input?0:lba, 0))
        goto reset;

    if(input){
        if(!write_fixture(data,capacity,lba))goto reset;
        for(unsigned i=0;i<256;i++){data[i*2]=(uint8_t)input[i];data[i*2+1]=(uint8_t)(input[i]>>8);}
        if(!nvme_command(&io,1,NVME_NAMESPACE,buffer,lba,0)||
           !nvme_command(&io,0,NVME_NAMESPACE,0,0,0))goto reset;
        ok=1;goto reset;
    }
    uint32_t sum = 0;
    for (unsigned i = 0; i < 512; i++)
        sum += data[i];
    if (checksum) *checksum = sum;
    if (out) for (unsigned i=0;i<256;i++) out[i]=(uint16_t)data[2*i]|(uint16_t)data[2*i+1]<<8;
    ok = 1;

reset:
    regs[NVME_CC / 4] &= ~NVME_ENABLE;
    if (!nvme_wait_ready(regs, 0, reset_ticks))
        goto unsafe;
    for (unsigned i = 0; i < NVME_DMA_PAGES; i++)
        pmm_free_page(dma + i * NVME_PAGE_SIZE);
restore:
    pci_write_command(controller, pci_command);
    return ok;

unsafe:
    /* A controller that could still own these pages must never reuse them. */
    pci_write_command(controller, pci_command & ~4u);
    failed_reset = 1;
    return 0;
}

/* Read-only access, using the existing diagnostic controller ownership path. */
int ata_ahci_test(uint32_t *sum) { return sum && ahci_read(0,0,sum,0,0); }
int ata_nvme_test(uint32_t *sum) { return sum && nvme_read(0,0,sum,0,0); }
int ata_ahci_read_sector(uint32_t lba,uint16_t *out) { return out && ahci_read(lba,out,0,0,0); }
int ata_nvme_read_sector(uint32_t lba,uint16_t *out) { return out && nvme_read(lba,out,0,0,0); }

int ata_ahci_capacity(uint64_t *size) { return size && ahci_read(0,0,0,size,0); }
int ata_nvme_capacity(uint64_t *size) { return size && nvme_read(0,0,0,size,0); }

int ata_ahci_fixture_write(uint32_t lba,const uint16_t *p){return p&&ahci_read(lba,0,0,0,p);}
int ata_nvme_fixture_write(uint32_t lba,const uint16_t *p){return p&&nvme_read(lba,0,0,0,p);}
