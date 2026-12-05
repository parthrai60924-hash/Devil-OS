#include <stdint.h>
#include "ata.h"
#include "serial.h"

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
