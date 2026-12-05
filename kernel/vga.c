#include <stdint.h>
#include "framebuffer.h"
#include "mmio.h"
#include "pci.h"
#include "serial.h"
#include "vga.h"

enum {
    DISPI_INDEX = 0x1ce, DISPI_DATA = 0x1cf,
    DISPI_ID = 0, DISPI_WIDTH = 1, DISPI_HEIGHT = 2, DISPI_BPP = 3,
    DISPI_ENABLE = 4, DISPI_VIRTUAL_WIDTH = 6, DISPI_X_OFFSET = 8,
    DISPI_Y_OFFSET = 9, DISPI_VRAM_64K = 10, ENABLE_LINEAR = 0x41
};

static const struct video_mode {
    uint16_t width, height;
    const char *label;
} modes[] = {
    { 800, 600, "800 X 600" },
    { 1024, 768, "1024 X 768" },
    { 1280, 720, "1280 X 720" },
    { 1360, 768, "1360 X 768" },
    { 1600, 900, "1600 X 900" },
    { 1920, 1080, "1920 X 1080" }
};

#define MODE_COUNT ((int)(sizeof(modes) / sizeof(modes[0])))
#define MAX_MODE_BYTES (1920u * 1080u * 4u)
static volatile void *video_memory;
static unsigned video_bytes;
static const char *status = "FIRMWARE FRAMEBUFFER";

static void out16(uint16_t port, uint16_t value)
{
    __asm__ volatile ("outw %0, %w1" : : "a"(value), "Nd"(port));
}

static uint16_t dispi_read(uint16_t reg)
{
    uint16_t value;
    out16(DISPI_INDEX, reg);
    __asm__ volatile ("inw %w1, %0" : "=a"(value) : "Nd"(DISPI_DATA));
    return value;
}

static void dispi_write(uint16_t reg, uint16_t value)
{
    out16(DISPI_INDEX, reg);
    out16(DISPI_DATA, value);
}

void vga_init(void)
{
    for (unsigned i = 0; i < pci_device_count(); i++) {
        const pci_device_t *device = pci_device_get(i);
        if (device->vendor_id != 0x1234 || device->device_id != 0x1111 ||
            device->class_code != 3 || device->subclass != 0)
            continue;

        uint16_t version = dispi_read(DISPI_ID);
        if (version < 0xb0c4 || version > 0xb0c5)
            break;

        unsigned bytes = (unsigned)dispi_read(DISPI_VRAM_64K) * 65536u;
        uint64_t bar = pci_mmio_bar0(device);
        if (!bar || bytes < 800u * 600u * 4u)
            break;
        video_bytes = bytes < MAX_MODE_BYTES ? bytes : MAX_MODE_BYTES;
        video_memory = mmio_map_boot_window(bar, video_bytes);
        if (video_memory) {
            pci_write_command(device, pci_read_command(device) | 2u);
            status = "QEMU VGA MODE SWITCHING READY";
            serial_print("VIDEO: Standard VGA mode switching ready.\r\n");
        }
        break;
    }
}

const char *vga_status(void)
{
    return status;
}

int vga_modes_available(void)
{
    return video_memory != 0;
}

static void program_mode(unsigned width, unsigned height)
{
    dispi_write(DISPI_ENABLE, 0);
    dispi_write(DISPI_WIDTH, width);
    dispi_write(DISPI_HEIGHT, height);
    dispi_write(DISPI_BPP, 32);
    dispi_write(DISPI_ENABLE, ENABLE_LINEAR);
    dispi_write(DISPI_VIRTUAL_WIDTH, width);
    dispi_write(DISPI_X_OFFSET, 0);
    dispi_write(DISPI_Y_OFFSET, 0);
}

int vga_cycle_mode(int direction)
{
    if (!video_memory)
        return 0;

    unsigned old_width = framebuffer_width();
    unsigned old_height = framebuffer_height();
    int index = 2;
    for (int i = 0; i < MODE_COUNT; i++)
        if (modes[i].width == old_width && modes[i].height == old_height)
            index = i;

    for (int i = 0; i < MODE_COUNT - 1; i++) {
        index = (index + direction + MODE_COUNT) % MODE_COUNT;
        const struct video_mode *mode = &modes[index];
        if ((unsigned)mode->width * mode->height * 4u > video_bytes)
            continue;

        program_mode(mode->width, mode->height);
        if (dispi_read(DISPI_WIDTH) != mode->width ||
            dispi_read(DISPI_HEIGHT) != mode->height ||
            dispi_read(DISPI_BPP) != 32 ||
            dispi_read(DISPI_VIRTUAL_WIDTH) != mode->width ||
            !framebuffer_set_rgb32(video_memory, mode->width, mode->height)) {
            program_mode(old_width, old_height);
            status = "MODE REJECTED - PREVIOUS MODE RESTORED";
            return 0;
        }

        status = "QEMU VGA - SOFTWARE RENDERING";
        serial_print("VIDEO: Active VGA mode ");
        serial_print(mode->label);
        serial_print("\r\n");
        return 1;
    }
    return 0;
}
