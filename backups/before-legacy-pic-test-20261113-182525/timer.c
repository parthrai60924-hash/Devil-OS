#include <stdint.h>

#include "timer.h"
#include "serial.h"

#define PIC1_COMMAND 0x20
#define PIC1_DATA    0x21
#define PIC2_COMMAND 0xA0
#define PIC2_DATA    0xA1

#define PIT_COMMAND  0x43
#define PIT_CHANNEL0 0x40

#define CMOS_ADDRESS 0x70
#define CMOS_DATA    0x71

#define PIT_FREQUENCY 1193182U
#define TIMER_FREQUENCY 100U

/*
 * Limine HHDM request.
 * This gives the kernel a virtual mapping for physical memory.
 */
struct devil_hhdm_response {
    uint64_t revision;
    uint64_t offset;
};

struct devil_hhdm_request {
    uint64_t id[4];
    uint64_t revision;
    struct devil_hhdm_response *response;
};

__attribute__((used, section(".requests")))
static volatile struct devil_hhdm_request devil_hhdm = {
    .id = {
        0xc7b1dd30df4c8b88,
        0x0a82e883a194f07b,
        0x48dcf1cb8ad2b852,
        0x63984e959a98244b
    },
    .revision = 0,
    .response = 0
};


static volatile uint64_t timer_ticks = 0;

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


static void timer_print_hex64(uint64_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    char buffer[16];

    for (int n = 15; n >= 0; n--) {
        buffer[n] = digits[value & 0xF];
        value >>= 4;
    }

    serial_print("0x");
    for (int n = 0; n < 16; n++)
        serial_write_char(buffer[n]);
}

static inline void io_wait(void)
{
    outb(0x80, 0);
}


static uint64_t read_msr(uint32_t msr)
{
    uint32_t low, high;

    __asm__ volatile (
        "rdmsr"
        : "=a"(low), "=d"(high)
        : "c"(msr)
    );

    return ((uint64_t)high << 32) | low;
}

static void write_msr(uint32_t msr, uint64_t value)
{
    uint32_t low = (uint32_t)value;
    uint32_t high = (uint32_t)(value >> 32);

    __asm__ volatile (
        "wrmsr"
        :
        : "c"(msr), "a"(low), "d"(high)
        : "memory"
    );
}

/*
 * Route legacy 8259 PIC interrupts through Local APIC LVT0
 * using ExtINT delivery mode.
 */
static int lapic_enable_legacy_pic_route(void)
{
    const uint32_t IA32_APIC_BASE = 0x1B;
    const uint64_t APIC_ENABLE = 1ULL << 11;
    const uint64_t X2APIC_ENABLE = 1ULL << 10;
    const uint64_t APIC_ADDRESS_MASK = 0x0000000FFFFFF000ULL;
    const uint32_t LAPIC_LVT0 = 0x350 / 4;
    const uint32_t LVT0_EXTINT_UNMASKED = 0x00000700;

    if (!devil_hhdm.response) {
        serial_print("ERROR: Limine HHDM response unavailable\r\n");
        return 0;
    }

    uint64_t apic_msr = read_msr(IA32_APIC_BASE);

    if (apic_msr & X2APIC_ENABLE) {
        serial_print("ERROR: x2APIC mode is active; MMIO route not changed\r\n");
        return 0;
    }

    if (!(apic_msr & APIC_ENABLE)) {
        apic_msr |= APIC_ENABLE;
        write_msr(IA32_APIC_BASE, apic_msr);
        apic_msr = read_msr(IA32_APIC_BASE);
    }

    if (!(apic_msr & APIC_ENABLE)) {
        serial_print("ERROR: Could not enable Local APIC\r\n");
        return 0;
    }

    serial_print("DIAGNOSTIC: HHDM response pointer = ");
    timer_print_hex64((uint64_t)(uintptr_t)devil_hhdm.response);
    serial_print("\r\n");

    uint64_t physical_base = apic_msr & APIC_ADDRESS_MASK;
    uint64_t virtual_base =
        devil_hhdm.response->offset + physical_base;

    serial_print("DIAGNOSTIC: LAPIC physical address = ");
    timer_print_hex64(physical_base);
    serial_print("\r\n");

    serial_print("DIAGNOSTIC: HHDM offset = ");
    timer_print_hex64(devil_hhdm.response->offset);
    serial_print("\r\n");

    serial_print("DIAGNOSTIC: LAPIC virtual address = ");
    timer_print_hex64(virtual_base);
    serial_print("\r\n");

    volatile uint32_t *lapic =
        (volatile uint32_t *)(uintptr_t)virtual_base;

    /*
     * LVT0 delivery mode 111 = ExtINT.
     * Bit 16 = 0 means unmasked.
     */
    lapic[LAPIC_LVT0] = LVT0_EXTINT_UNMASKED;

    __asm__ volatile ("mfence" ::: "memory");

    uint32_t readback = lapic[LAPIC_LVT0];

    if ((readback & 0x00010700) != LVT0_EXTINT_UNMASKED) {
        serial_print("ERROR: Local APIC LVT0 configuration failed\r\n");
        return 0;
    }

    serial_print("LAPIC: Legacy PIC ExtINT route enabled\r\n");
    return 1;
}

static void pic_remap(void)
{
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);

    outb(PIC1_COMMAND, 0x11);
    io_wait();
    outb(PIC2_COMMAND, 0x11);
    io_wait();

    outb(PIC1_DATA, 0x20);
    io_wait();
    outb(PIC2_DATA, 0x28);
    io_wait();

    outb(PIC1_DATA, 0x04);
    io_wait();
    outb(PIC2_DATA, 0x02);
    io_wait();

    outb(PIC1_DATA, 0x01);
    io_wait();
    outb(PIC2_DATA, 0x01);
    io_wait();

    /* Enable only master PIC IRQ0. */
    outb(PIC1_DATA, 0xFE);
    outb(PIC2_DATA, 0xFF);
}

static void pit_configure(void)
{
    uint16_t divisor =
        (uint16_t)(PIT_FREQUENCY / TIMER_FREQUENCY);

    outb(PIT_COMMAND, 0x36);
    outb(PIT_CHANNEL0, (uint8_t)divisor);
    outb(PIT_CHANNEL0, (uint8_t)(divisor >> 8));
}

void timer_init(void)
{
    __asm__ volatile ("cli");

    timer_ticks = 0;

    pic_remap();

    if (!lapic_enable_legacy_pic_route()) {
        serial_print("WARNING: Hardware timer route may not work\r\n");
    }

    pit_configure();

    serial_print("PIC: IRQ0 enabled\r\n");
    serial_print("PIT: 100 Hz configured\r\n");
}

void timer_irq_handler(void)
{
    timer_ticks++;

    /* End-of-interrupt acknowledgement. */
    outb(PIC1_COMMAND, 0x20);
}

uint64_t timer_get_ticks(void)
{
    return timer_ticks;
}

uint64_t timer_get_seconds(void)
{
    return timer_ticks / TIMER_FREQUENCY;
}

/* CMOS RTC access */

static uint8_t cmos_read(uint8_t reg)
{
    outb(CMOS_ADDRESS, (uint8_t)(reg | 0x80));
    return inb(CMOS_DATA);
}

static int rtc_update_in_progress(void)
{
    return (cmos_read(0x0A) & 0x80) != 0;
}

static uint8_t bcd_to_binary(uint8_t value)
{
    return (uint8_t)((value & 0x0F) +
                     ((value / 16) * 10));
}

static void rtc_wait(void)
{
    while (rtc_update_in_progress())
        __asm__ volatile ("pause");
}

static int rtc_read_values(uint8_t *second,
                           uint8_t *minute,
                           uint8_t *hour,
                           uint8_t *day,
                           uint8_t *month,
                           uint8_t *year)
{
    uint8_t s1, m1, h1, d1, mo1, y1;
    uint8_t s2, m2, h2, d2, mo2, y2;

    uint8_t status_b;

    for (int attempt = 0; attempt < 10; attempt++) {
        rtc_wait();

        s1  = cmos_read(0x00);
        m1  = cmos_read(0x02);
        h1  = cmos_read(0x04);
        d1  = cmos_read(0x07);
        mo1 = cmos_read(0x08);
        y1  = cmos_read(0x09);

        status_b = cmos_read(0x0B);

        rtc_wait();

        s2  = cmos_read(0x00);
        m2  = cmos_read(0x02);
        h2  = cmos_read(0x04);
        d2  = cmos_read(0x07);
        mo2 = cmos_read(0x08);
        y2  = cmos_read(0x09);

        if (s1 == s2 && m1 == m2 && h1 == h2 &&
            d1 == d2 && mo1 == mo2 && y1 == y2)
            break;

        if (attempt == 9)
            return 0;
    }

    uint8_t hour_pm = h2 & 0x80;
    h2 &= 0x7F;

    if (!(status_b & 0x04)) {
        s2  = bcd_to_binary(s2);
        m2  = bcd_to_binary(m2);
        h2  = bcd_to_binary(h2);
        d2  = bcd_to_binary(d2);
        mo2 = bcd_to_binary(mo2);
        y2  = bcd_to_binary(y2);
    }

    if (!(status_b & 0x02)) {
        h2 %= 12;
        if (hour_pm)
            h2 += 12;
    }

    *second = s2;
    *minute = m2;
    *hour = h2;
    *day = d2;
    *month = mo2;
    *year = y2;

    return 1;
}

static void two_digits(char *out, uint8_t value)
{
    out[0] = (char)('0' + (value / 10) % 10);
    out[1] = (char)('0' + value % 10);
}

int timer_read_rtc(char *time_text, char *date_text)
{
    if (!time_text || !date_text)
        return 0;

    uint8_t second, minute, hour, day, month, year;

    if (!rtc_read_values(&second, &minute, &hour,
                         &day, &month, &year))
        return 0;

    if (hour > 23 || minute > 59 || second > 59 ||
        day < 1 || day > 31 || month < 1 || month > 12)
        return 0;

    two_digits(&time_text[0], hour);
    time_text[2] = ':';
    two_digits(&time_text[3], minute);
    time_text[5] = ':';
    two_digits(&time_text[6], second);
    time_text[8] = '\0';

    two_digits(&date_text[0], day);
    date_text[2] = '/';
    two_digits(&date_text[3], month);
    date_text[5] = '/';
    two_digits(&date_text[6], year);
    date_text[8] = '\0';

    return 1;
}
