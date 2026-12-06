#include <stdint.h>
#include "audio.h"
#include "memory.h"
#include "mmio.h"
#include "pci.h"
#include "serial.h"
#include "timer.h"

enum {
    GCAP = 0x00, GCTL = 0x08, STATESTS = 0x0e, INTCTL = 0x20,
    CORBCTL = 0x4c, RIRBCTL = 0x5c, ICW = 0x60, IRR = 0x64, ICS = 0x68,
    STREAM_BASE = 0x80, STREAM_STRIDE = 0x20,
    SD_CONTROL = 0, SD_TAG = 2, SD_STATUS = 3, SD_POSITION = 4,
    SD_CBL = 8, SD_LVI = 12, SD_FORMAT = 18, SD_BDL = 24,
    STREAM_RESET = 1, STREAM_RUN = 2, STREAM_ERRORS = 0x18,
    PCM_FORMAT = 0x0011, PAGE_BYTES = 4096, AUDIO_BYTES = 2 * PAGE_BYTES
};

typedef struct {
    uint64_t address;
    uint32_t bytes;
    uint32_t flags;
} audio_buffer_descriptor_t;

_Static_assert(sizeof(audio_buffer_descriptor_t) == 16, "Intel HDA BDL layout");

static volatile uint8_t *mmio;
static unsigned codec;
static unsigned output_stream, output_pin, output_node;
static unsigned input_stream, input_pin, input_node;
static uint64_t bdl_address;
static volatile int16_t *samples[2];
static unsigned volume = 35;
static const char *status = "NO INTEL HD AUDIO CONTROLLER";

static volatile uint16_t *reg16(unsigned offset)
{
    return (volatile uint16_t *)(mmio + offset);
}

static volatile uint32_t *reg32(unsigned offset)
{
    return (volatile uint32_t *)(mmio + offset);
}

static int wait_register(unsigned offset, uint32_t mask, uint32_t expected, int wide)
{
    uint64_t start = timer_monotonic_ticks();
    for (unsigned poll = 0; poll < 4000000; poll++) {
        uint32_t value = wide ? *reg32(offset) : *reg16(offset);
        if ((value & mask) == expected)
            return 1;
        if (timer_monotonic_ticks() - start >= 75)
            break;
        __asm__ volatile ("pause");
    }
    return 0;
}

static int codec_command(unsigned node, unsigned verb, uint32_t *response)
{
    if (!wait_register(ICS, 1, 0, 0))
        return 0;
    *reg16(ICS) = 2;
    *reg32(ICW) = codec << 28 | node << 20 | verb;
    *reg16(ICS) = 1;
    if (!wait_register(ICS, 3, 2, 0))
        return 0;
    if (response)
        *response = *reg32(IRR);
    *reg16(ICS) = 2;
    return 1;
}

static int codec_parameter(unsigned node, unsigned parameter, uint32_t *response)
{
    return codec_command(node, 0xf0000u | parameter, response);
}

static unsigned first_node(uint32_t response)
{
    return (response >> 16) & 255;
}

static int find_codec_widgets(void)
{
    unsigned present = *reg16(STATESTS) & 0x7fffu;
    if (!present)
        return 0;

    for (codec = 0; codec < 15; codec++)
        if (present & (1u << codec))
            break;

    uint32_t groups;
    if (!codec_parameter(0, 4, &groups))
        return 0;
    for (unsigned i = 0; i < (groups & 255); i++) {
        unsigned group = first_node(groups) + i;
        uint32_t type, widgets;
        if (group > 127 || !codec_parameter(group, 5, &type) || (type & 255) != 1 ||
            !codec_parameter(group, 4, &widgets))
            continue;

        for (unsigned j = 0; j < (widgets & 255); j++) {
            unsigned node = first_node(widgets) + j;
            uint32_t capability;
            if (node > 127 || !codec_parameter(node, 9, &capability))
                continue;

            unsigned kind = (capability >> 20) & 15;
            if (kind == 0 && !output_node)
                output_node = node;
            if (kind == 1 && !input_node)
                input_node = node;
            if (kind == 4) {
                uint32_t pin;
                if (!codec_parameter(node, 12, &pin))
                    continue;
                if ((pin & (1u << 4)) && !output_pin)
                    output_pin = node;
                if ((pin & (1u << 5)) && !input_pin)
                    input_pin = node;
            }
        }
    }
    return output_node && output_pin;
}

static int allocate_buffers(void)
{
    uint64_t pages[3];
    for (unsigned i = 0; i < 3; i++) {
        pages[i] = pmm_alloc_page();
        if (!pages[i]) {
            while (i)
                pmm_free_page(pages[--i]);
            return 0;
        }
    }

    uint64_t hhdm = memory_get_hhdm_offset();
    bdl_address = pages[0];
    volatile audio_buffer_descriptor_t *bdl =
        (volatile audio_buffer_descriptor_t *)(hhdm + bdl_address);
    for (unsigned i = 0; i < 2; i++) {
        bdl[i].address = pages[i + 1];
        bdl[i].bytes = PAGE_BYTES;
        bdl[i].flags = 0;
        samples[i] = (volatile int16_t *)(hhdm + pages[i + 1]);
    }
    return 1;
}

void audio_init(void)
{
    for (unsigned i = 0; i < pci_device_count(); i++) {
        const pci_device_t *device = pci_device_get(i);
        if (device->class_code != 4 || device->subclass != 3 || device->vendor_id != 0x8086)
            continue;

        uint64_t address = pci_mmio_bar0(device);
        mmio = address ? mmio_map_boot_window(address, 0x4000) : 0;
        status = "HD AUDIO REGISTER MAPPING FAILED";
        if (!mmio)
            break;

        uint16_t original = pci_read_command(device);
        pci_write_command(device, (original | 2u) & ~4u);
        *reg32(INTCTL) = 0;
        mmio[CORBCTL] = 0;
        mmio[RIRBCTL] = 0;
        *reg32(GCTL) = 0;
        status = "HD AUDIO CONTROLLER RESET FAILED";
        if (!wait_register(GCTL, 1, 0, 1))
            goto failed;
        *reg32(GCTL) = 1;
        if (!wait_register(GCTL, 1, 1, 1))
            goto failed;

        unsigned cap = *reg16(GCAP);
        unsigned inputs = (cap >> 8) & 15;
        unsigned outputs = cap >> 12;
        status = "HD AUDIO CODEC OR OUTPUT PATH UNAVAILABLE";
        if (!outputs || !find_codec_widgets())
            goto failed;

        output_stream = STREAM_BASE + inputs * STREAM_STRIDE;
        if (inputs && input_node && input_pin)
            input_stream = STREAM_BASE;
        status = "HD AUDIO DMA BUFFERS UNAVAILABLE";
        if (!allocate_buffers())
            goto failed;
        pci_write_command(device, original | 6u);
        status = input_stream ? "HD AUDIO OUTPUT AND INPUT READY" : "HD AUDIO OUTPUT READY";
        break;

failed:
        pci_write_command(device, original & ~4u);
        mmio = 0;
        break;
    }

    serial_print("AUDIO: ");
    serial_print(status);
    serial_print("\r\n");
}

const char *audio_status(void)
{
    return status;
}

unsigned audio_volume(void)
{
    return volume;
}

void audio_adjust_volume(int delta)
{
    int adjusted = (int)volume + delta;
    volume = adjusted < 0 ? 0 : adjusted > 100 ? 100 : adjusted;
}

static void fill_buffers(int capture)
{
    for (unsigned page = 0; page < 2; page++) {
        for (unsigned frame = 0; frame < PAGE_BYTES / 4; frame++) {
            int phase = frame % 64;
            int triangle = phase < 32 ? phase : 64 - phase;
            int sample = capture ? 0 : (triangle - 16) * (int)volume * 8;
            samples[page][frame * 2] = sample;
            samples[page][frame * 2 + 1] = sample;
        }
    }
}

static void configure_amp(unsigned node, unsigned parameter, unsigned flags)
{
    uint32_t capability;
    if (codec_parameter(node, parameter, &capability) && capability)
        codec_command(node, 0x30000u | flags | ((capability >> 8) & 127), 0);
}

static int audio_transfer(int capture)
{
    unsigned stream = capture ? input_stream : output_stream;
    unsigned pin = capture ? input_pin : output_pin;
    unsigned node = capture ? input_node : output_node;
    unsigned tag = capture ? 2 : 1;
    if (!mmio || !stream)
        return 0;

    mmio[stream + SD_CONTROL] = STREAM_RESET;
    if (!wait_register(stream + SD_CONTROL, STREAM_RESET, STREAM_RESET, 0))
        return 0;
    mmio[stream + SD_CONTROL] = 0;
    if (!wait_register(stream + SD_CONTROL, STREAM_RESET, 0, 0))
        return 0;

    fill_buffers(capture);
    mmio[stream + SD_STATUS] = 0x1c;
    mmio[stream + SD_TAG] = tag << 4;
    *reg32(stream + SD_CBL) = AUDIO_BYTES;
    *reg16(stream + SD_LVI) = 1;
    *reg16(stream + SD_FORMAT) = PCM_FORMAT;
    *reg32(stream + SD_BDL) = (uint32_t)bdl_address;
    *reg32(stream + SD_BDL + 4) = bdl_address >> 32;

    if (!codec_command(node, 0x20000u | PCM_FORMAT, 0) ||
        !codec_command(node, 0x70600u | (tag << 4), 0) ||
        !codec_command(pin, 0x70700u | (capture ? 0x20 : 0x40), 0))
        return 0;

    if (capture)
        configure_amp(node, 0x0d, 0x7000);
    else
        configure_amp(node, 0x12, 0xb000);

    mmio[stream + SD_CONTROL] = STREAM_RUN;
    uint64_t start = timer_monotonic_ticks();
    unsigned moved = 0, previous = *reg32(stream + SD_POSITION);
    for (unsigned poll = 0; poll < 20000000; poll++) {
        unsigned position = *reg32(stream + SD_POSITION);
        if (position != previous)
            moved = 1;
        previous = position;
        if (timer_monotonic_ticks() - start >= (capture ? 60 : 70))
            break;
        __asm__ volatile ("pause");
    }

    mmio[stream + SD_CONTROL] = 0;
    int stopped = wait_register(stream + SD_CONTROL, STREAM_RUN, 0, 0);
    codec_command(node, 0x70600u, 0);
    if (capture)
        codec_command(pin, 0x70700u, 0);
    return stopped && moved && !(mmio[stream + SD_STATUS] & STREAM_ERRORS);
}

int audio_play_test(void)
{
    int complete = audio_transfer(0);
    serial_print(complete ? "AUDIO: Playback DMA advanced.\r\n"
                          : "AUDIO: Playback test failed.\r\n");
    return complete;
}

int audio_test_input(unsigned *peak)
{
    if (!peak) return 0;
    *peak = 0;
    if (!audio_transfer(1)) {
        serial_print("AUDIO: Input DMA test failed.\r\n");
        return 0;
    }

    for (unsigned page = 0; page < 2; page++) {
        for (unsigned i = 0; i < PAGE_BYTES / 2; i++) {
            int sample = samples[page][i];
            unsigned amplitude = sample < 0 ? -sample : sample;
            if (amplitude > *peak)
                *peak = amplitude;
        }
    }
    fill_buffers(1);
    serial_print("AUDIO: Input DMA advanced.\r\n");
    return 1;
}
