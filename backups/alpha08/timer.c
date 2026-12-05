
#include <stdint.h>

#include "timer.h"
#include "serial.h"

#define PIC1_COMMAND 0x20
#define PIC1_DATA    0x21
#define PIC2_COMMAND 0xA0
#define PIC2_DATA    0xA1

#define PIT_COMMAND  0x43
#define PIT_CHANNEL0 0x40

#define PIT_FREQUENCY 1193182
#define TIMER_FREQUENCY 100

static volatile uint64_t timer_ticks = 0;

static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1"
                      :
                      : "a"(value), "Nd"(port));
}

static inline void io_wait(void)
{
    outb(0x80, 0);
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

    /* Only IRQ0 is enabled. */
    outb(PIC1_DATA, 0xFE);
    outb(PIC2_DATA, 0xFF);
}

static void pit_configure(void)
{
    uint16_t divisor =
        (uint16_t)(PIT_FREQUENCY / TIMER_FREQUENCY);

    outb(PIT_COMMAND, 0x36);

    outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0, (uint8_t)(divisor >> 8));
}

void timer_init(void)
{
    __asm__ volatile ("cli");

    timer_ticks = 0;

    pic_remap();
    pit_configure();

    serial_print("PIC: Remapped to vectors 32-47\r\n");
    serial_print("PIC: Only IRQ0 enabled\r\n");
    serial_print("PIT: Configured for 100 Hz\r\n");
}

void timer_irq_handler(void)
{
    timer_ticks++;

    /* Acknowledge IRQ0 on the master PIC. */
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
