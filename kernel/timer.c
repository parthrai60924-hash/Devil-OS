#include <stdint.h>

#include "timer.h"
#include "mmio.h"
#include "serial.h"
#include "scheduler.h"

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

static volatile uint64_t timer_ticks = 0;
static volatile uint32_t *lapic_eoi;
static unsigned lapic_eoi_x2;
static volatile const uint64_t *hpet_counter;
static uint64_t hpet_start;
static uint64_t hpet_pit_ticks;
static uint32_t hpet_period_fs;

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


static inline void io_wait(void)
{
    outb(0x80, 0);
}


static uint64_t read_msr(uint32_t msr)
{
    uint32_t low, high;
    __asm__ volatile ("rdmsr"
                      : "=a"(low), "=d"(high)
                      : "c"(msr));
    return ((uint64_t)high << 32) | low;
}

static void write_msr(uint32_t msr, uint64_t value)
{
    uint32_t low = (uint32_t)value;
    uint32_t high = (uint32_t)(value >> 32);

    __asm__ volatile ("wrmsr"
                      :
                      : "c"(msr), "a"(low), "d"(high)
                      : "memory");
}

/*
 * Test legacy 8259 PIC delivery without touching LAPIC MMIO.
 * This is a diagnostic compatibility path, not the final APIC design.
 */
static int lapic_disable_for_legacy_pic(void)
{
    const uint32_t IA32_APIC_BASE = 0x1B;
    const uint64_t APIC_ENABLE = 1ULL << 11;
    const uint64_t X2APIC_ENABLE = 1ULL << 10;

    uint64_t value = read_msr(IA32_APIC_BASE);

    if (value & X2APIC_ENABLE) {
        serial_print("ERROR: x2APIC active; legacy PIC test skipped\r\n");
        return 0;
    }

    value &= ~APIC_ENABLE;
    write_msr(IA32_APIC_BASE, value);

    value = read_msr(IA32_APIC_BASE);

    if (value & APIC_ENABLE) {
        serial_print("ERROR: Could not disable Local APIC\r\n");
        return 0;
    }

    serial_print("APIC: Globally disabled for legacy PIC test\r\n");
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

static void timer_init_mode(int preserve_apic)
{
    __asm__ volatile ("cli");

    timer_ticks = 0;

    pic_remap();

    if(preserve_apic){
        serial_print("APIC: Preserving bootloader local APIC for MP power service\r\n");
    }else if (!lapic_disable_for_legacy_pic()) {
        serial_print("WARNING: Legacy PIC route may not work\r\n");
    }

    pit_configure();

    serial_print("PIC: IRQ0 enabled\r\n");
    serial_print("PIT: 100 Hz configured\r\n");
}

void timer_init(void){timer_init_mode(0);}
void timer_init_mp(void){timer_init_mode(1);}

static uint32_t ioapic_read(volatile uint32_t *io, unsigned reg)
{
    io[0] = reg;
    return io[4];
}

static void ioapic_write(volatile uint32_t *io, unsigned reg, uint32_t value)
{
    io[0] = reg;
    io[4] = value;
}

static uint32_t timer_lapic_read(volatile uint32_t *local,unsigned x2,unsigned reg){
    return x2?(uint32_t)read_msr(0x800u+(reg>>4)):local[reg/4];
}
static void timer_lapic_write(volatile uint32_t *local,unsigned x2,unsigned reg,uint32_t value){
    if(x2)write_msr(0x800u+(reg>>4),value);else local[reg/4]=value;
}
int timer_enable_ioapic(uint32_t local_base, uint32_t io_base, uint32_t gsi_base,
                        uint32_t timer_gsi, unsigned flags)
{
    const uint32_t apic_msr = 0x1b;
    const uint32_t enable = 1u << 11;
    const uint32_t mask = 1u << 16;
    unsigned polarity = flags & 3, trigger = (flags >> 2) & 3;
    uint64_t apic_base = read_msr(apic_msr);
    unsigned x2=(apic_base&(1u<<10))!=0;
    if (!local_base || !io_base || (io_base & 4095) || (local_base & 4095) ||
        (apic_base & 0xffffff000ULL) != local_base || (x2&&!(apic_base&enable)) ||
        flags > 15 || polarity == 2 || trigger == 2 || timer_gsi < gsi_base){
        serial_print("TIMER: IOAPIC routing rejected invalid topology or APIC mode.\r\n");
        return 0;
    }

    volatile uint32_t *io = mmio_map_boot_window(io_base, 4096);
    volatile uint32_t *local = x2?0:mmio_map_boot_window(local_base, 4096);
    if (!io || (!x2&&!local)){serial_print("TIMER: IOAPIC MMIO mapping unavailable.\r\n");return 0;}
    unsigned pin = timer_gsi - gsi_base;
    /* Legacy IOAPIC physical destinations are eight bits without interrupt remapping. */
    if(x2&&timer_lapic_read(local,x2,0x20)>255u){serial_print("TIMER: x2APIC destination requires interrupt remapping.\r\n");return 0;}
    unsigned last = (ioapic_read(io, 1) >> 16) & 255;
    if (last > 119 || pin > last){serial_print("TIMER: IOAPIC IRQ pin unavailable.\r\n");return 0;}

    __asm__ volatile ("cli" ::: "memory");
    outb(PIC1_DATA, 0xff);
    if(!x2)write_msr(apic_msr, apic_base | enable);
    if (!(read_msr(apic_msr) & enable)) {
        outb(PIC1_DATA, 0xfe);
        __asm__ volatile ("sti" ::: "memory");
        return 0;
    }

    uint32_t saved_tpr=timer_lapic_read(local,x2,0x80);
    uint32_t saved_svr=timer_lapic_read(local,x2,0xf0);
    uint32_t saved_lint0=timer_lapic_read(local,x2,0x350);
    uint32_t saved_routes[120];
    unsigned reg = 0x10 + 2 * pin;
    uint32_t saved_destination = ioapic_read(io, reg + 1);
    for (unsigned i = 0; i <= last; i++) {
        unsigned entry = 0x10 + 2 * i;
        saved_routes[i] = ioapic_read(io, entry);
        ioapic_write(io, entry, saved_routes[i] | mask);
    }
    timer_lapic_write(local,x2,0x80,0);
    timer_lapic_write(local,x2,0x350,saved_lint0|mask);
    timer_lapic_write(local,x2,0xf0,(saved_svr&~0xffu)|0x1ffu);
    lapic_eoi=x2?0:&local[0xb0/4];lapic_eoi_x2=x2;
    uint32_t dest=timer_lapic_read(local,x2,0x20);
    ioapic_write(io,reg+1,x2?dest<<24:dest&0xff000000u);
    uint32_t route = 32;
    if (polarity == 3)
        route |= 1u << 13;
    if (trigger == 3)
        route |= 1u << 15;
    ioapic_write(io, reg, route);
    uint64_t first = timer_ticks;
    __asm__ volatile ("sti" ::: "memory");
    for (unsigned poll = 0; poll < 10000000; poll++) {
        if (timer_ticks - first >= 2) {
            serial_print("TIMER: PIT IRQ0 delivered through IOAPIC.\r\n");
            return 1;
        }
        __asm__ volatile ("pause");
    }

    __asm__ volatile ("cli" ::: "memory");
    ioapic_write(io, reg, route | mask);
    timer_lapic_write(local,x2,0xf0,saved_svr);
    timer_lapic_write(local,x2,0x350,saved_lint0);
    timer_lapic_write(local,x2,0x80,saved_tpr);
    if(!x2)write_msr(apic_msr,apic_base);
    lapic_eoi=0;lapic_eoi_x2=0;
    ioapic_write(io, reg + 1, saved_destination);
    for (unsigned i = 0; i <= last; i++)
        ioapic_write(io, 0x10 + 2 * i, saved_routes[i]);
    outb(PIC1_DATA, 0xfe);
    __asm__ volatile ("sti" ::: "memory");
    serial_print("TIMER: IOAPIC routing timed out; restored PIC.\r\n");
    return 0;
}

int timer_uses_ioapic(void)
{
    return lapic_eoi != 0 || lapic_eoi_x2;
}

uint64_t *timer_irq_handler(uint64_t *frame)
{
    timer_ticks++;

    if(lapic_eoi_x2)write_msr(0x80b,0);
    else if (lapic_eoi)
        *lapic_eoi = 0;
    else
        outb(PIC1_COMMAND, 0x20);

    return scheduler_tick(frame);
}

uint64_t timer_get_ticks(void)
{
    return timer_ticks;
}

void timer_use_hpet(volatile const uint64_t *counter, uint32_t period_fs)
{
    hpet_start = *counter;
    hpet_pit_ticks = timer_ticks;
    hpet_period_fs = period_fs;
    hpet_counter = counter;
}

int timer_uses_hpet(void)
{
    return hpet_counter != 0;
}

/* 100 Hz monotonic clock for driver timeouts; separate from scheduler ticks. */
uint64_t timer_monotonic_ticks(void){
    if(!hpet_counter)return timer_ticks;
    uint64_t elapsed=*hpet_counter-hpet_start;
    uint64_t high=(elapsed/1000000000ULL)*hpet_period_fs;
    uint64_t low=(elapsed%1000000000ULL)*hpet_period_fs+(high%10000ULL)*1000000000ULL;
    return hpet_pit_ticks+high/10000ULL+low/10000000000000ULL;
}
uint64_t timer_get_seconds(void)
{
    if (!hpet_counter)
        return timer_ticks / TIMER_FREQUENCY;

    uint64_t elapsed = *hpet_counter - hpet_start;
    /* Split the product so tick-to-time conversion needs only 64-bit arithmetic. */
    uint64_t high = (elapsed / 1000000000ULL) * hpet_period_fs;
    uint64_t low = (elapsed % 1000000000ULL) * hpet_period_fs;
    low += (high % 1000000ULL) * 1000000000ULL;
    low += (hpet_pit_ticks % TIMER_FREQUENCY) * (1000000000000000ULL / TIMER_FREQUENCY);
    return hpet_pit_ticks / TIMER_FREQUENCY + high / 1000000ULL +
           low / 1000000000000000ULL;
}

/* CMOS RTC access */

static uint8_t cmos_read(uint8_t reg)
{
    outb(CMOS_ADDRESS, reg);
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

static int rtc_wait(void)
{
    for (unsigned poll = 0; poll < 100000; poll++) {
        if (!rtc_update_in_progress())
            return 1;
        __asm__ volatile ("pause");
    }
    return 0;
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
        if (!rtc_wait())
            return 0;

        s1  = cmos_read(0x00);
        m1  = cmos_read(0x02);
        h1  = cmos_read(0x04);
        d1  = cmos_read(0x07);
        mo1 = cmos_read(0x08);
        y1  = cmos_read(0x09);

        status_b = cmos_read(0x0B);

        if (!rtc_wait())
            return 0;

        s2  = cmos_read(0x00);
        m2  = cmos_read(0x02);
        h2  = cmos_read(0x04);
        d2  = cmos_read(0x07);
        mo2 = cmos_read(0x08);
        y2  = cmos_read(0x09);

        if (s1 == s2 && m1 == m2 && h1 == h2 &&
            d1 == d2 && mo1 == mo2 && y1 == y2 &&
            !rtc_update_in_progress() && status_b == cmos_read(0x0B))
            break;

        if (attempt == 9)
            return 0;
    }

    uint8_t hour_pm = h2 & 0x80;
    h2 &= 0x7F;

    if (!(status_b & 0x04)) {
        const uint8_t fields[] = {s2, m2, h2, d2, mo2, y2};
        for (unsigned i = 0; i < sizeof(fields); i++)
            if ((fields[i] & 15) > 9 || (fields[i] >> 4) > 9)
                return 0;
        s2  = bcd_to_binary(s2);
        m2  = bcd_to_binary(m2);
        h2  = bcd_to_binary(h2);
        d2  = bcd_to_binary(d2);
        mo2 = bcd_to_binary(mo2);
        y2  = bcd_to_binary(y2);
    }

    if (!(status_b & 0x02)) {
        if (h2 < 1 || h2 > 12)
            return 0;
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

    static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    /* The existing two-digit display uses the 2000–2099 calendar. */
    unsigned leap_day = month == 2 && year % 4 == 0;
    if (year > 99 || day > days[month - 1] + leap_day)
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
