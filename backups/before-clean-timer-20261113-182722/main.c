#include <stdint.h>
#include <limine.h>

#include "cpu.h"
#include "memory.h"
#include "framebuffer.h"
#include "serial.h"
#include "gui.h"
#include "keyboard.h"
#include "shell.h"
#include "interrupts.h"
#include "timer.h"

__attribute__((used, section(".requests_start")))
static volatile uint64_t request_start_marker[4] = {
    0xf6b8f4b39de7d1ae,
    0xfab91a6940fcb9cf,
    0x785c6ed015d3e316,
    0x181e920a7852b9d9
};

__attribute__((used, section(".requests")))
static volatile uint64_t base_revision[3] = {
    0xf9562b2d5c95a6c8,
    0x6a7b384944536bdc,
    6
};

__attribute__((used, section(".requests_end")))
static volatile uint64_t request_end_marker[2] = {
    0xadc0e0531bb10d03,
    0x9572709f31764c62
};

static void print_number(uint64_t value)
{
    char buffer[24];
    char reverse[24];
    uint32_t length = 0;

    if (value == 0) {
        serial_print("0");
        return;
    }

    while (value && length < sizeof(reverse)) {
        reverse[length++] = (char)('0' + value % 10);
        value /= 10;
    }

    for (uint32_t i = 0; i < length; i++)
        buffer[i] = reverse[length - 1 - i];

    buffer[length] = '\0';
    serial_print(buffer);
}

void kernel_main(void)
{
    uint64_t last_reported_second = UINT64_MAX;
    uint64_t last_refresh_tick = UINT64_MAX;

    serial_init();
    serial_print("\r\nDEVIL OS Alpha 0.9 TIMER TEST\r\n");

    if (base_revision[2] != 0) {
        serial_print("ERROR: Limine revision unavailable\r\n");
        for (;;)
            __asm__ volatile ("cli; hlt");
    }

    interrupts_init();
    cpu_print_vendor();

    if (!framebuffer_init()) {
        serial_print("ERROR: Framebuffer unavailable\r\n");
        for (;;)
            __asm__ volatile ("cli; hlt");
    }

    gui_init();

    if (!memory_init())
        serial_print("WARNING: RAM information unavailable\r\n");

    keyboard_init();
    shell_init();

    timer_init();

    serial_print("Enabling CPU interrupts...\r\n");
    __asm__ volatile ("sti" ::: "memory");

    serial_print("TEST: Triggering software interrupt 0x20...\r\n");
    __asm__ volatile ("int $0x20" ::: "memory");

    serial_print("TEST: Timer ticks after software interrupt = ");
    print_number(timer_get_ticks());
    serial_print("\r\n");

    serial_print("Interrupts enabled. Waiting for PIT ticks...\r\n");

    for (;;) {
        char key = keyboard_poll();

        if (key)
            shell_handle_key(key);

        uint64_t ticks = timer_get_ticks();

        /*
         * Refresh the display 10 times per second.
         * This also makes the tick counter visible while testing.
         */
        if (ticks != last_refresh_tick &&
            (ticks % 10) == 0) {
            last_refresh_tick = ticks;

            gui_set_system_info(
                cpu_get_brand(),
                memory_get_usable_bytes() / (1024ULL * 1024ULL),
                ticks,
                timer_get_seconds()
            );

            gui_draw();
        }

        uint64_t seconds = timer_get_seconds();

        if (seconds != last_reported_second) {
            last_reported_second = seconds;

            serial_print("PIT ticks: ");
            print_number(timer_get_ticks());
            serial_print(" | uptime: ");
            print_number(seconds);
            serial_print(" seconds\r\n");

            char rtc_time[9];
            char rtc_date[9];

            if (timer_read_rtc(rtc_time, rtc_date)) {
                serial_print("RTC: ");
                serial_print(rtc_date);
                serial_print(" ");
                serial_print(rtc_time);
                serial_print("\r\n");
            } else {
                serial_print("RTC: read unavailable\r\n");
            }
        }

        __asm__ volatile ("pause");
    }
}
