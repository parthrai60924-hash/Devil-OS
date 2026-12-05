#include <stdint.h>
#include <limine.h>

#include "cpu.h"
#include "memory.h"
#include "framebuffer.h"
#include "serial.h"
#include "gui.h"
#include "keyboard.h"
#include "mouse.h"
#include "shell.h"
#include "interrupts.h"
#include "timer.h"
#include "ata.h"
#include "scheduler.h"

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

    serial_init();
    ata_init();
    serial_print("\r\nDEVIL OS Alpha 1.6\r\n");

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

    if (mouse_init((int)framebuffer_width(), (int)framebuffer_height())) {
        serial_print("MOUSE: PS/2 initialized\r\n");
    } else {
        serial_print("MOUSE: PS/2 initialization FAILED\r\n");
    }

    gui_init();

    if (!memory_init())
        serial_print("WARNING: RAM information unavailable\r\n");

    keyboard_init();
    shell_init();

    scheduler_init();
    serial_print("SCHEDULER: Alpha 2.0 initialized\\r\\n");

    timer_init();

    char rtc_time[9];
    char rtc_date[9];

    if (timer_read_rtc(rtc_time, rtc_date))
        gui_set_clock(rtc_time, rtc_date);

    gui_draw();

    serial_print("Enabling CPU interrupts...\r\n");
    __asm__ volatile ("sti" ::: "memory");



    serial_print("Interrupts enabled. Waiting for PIT ticks...\r\n");

    for (;;) {
        char key = keyboard_poll();

        if (key && gui_handle_key(key)) {
                /* Built-in GUI application handled the key. */
            } else if (key && gui_app_manager_accepts_keyboard()) {
            serial_print("APP MANAGER KEY: ");
            serial_write_char(key);
            serial_print("\r\n");
            gui_app_manager_handle_key(key);
        } else if (key && gui_accepts_keyboard()) {
            serial_print("KEY RECEIVED: ");
            serial_write_char(key);
            serial_print("\r\n");
            shell_handle_key(key);
        }

        if (mouse_poll()) {
            gui_handle_mouse(
                mouse_get_x(),
                mouse_get_y(),
                mouse_get_buttons()
            );
        }

        uint64_t ticks = timer_get_ticks();

        uint64_t seconds = timer_get_seconds();

        if (seconds != last_reported_second) {
            last_reported_second = seconds;

            gui_set_system_info(
                cpu_get_brand(),
                memory_get_usable_bytes() / (1024ULL * 1024ULL),
                ticks,
                seconds
            );
            gui_update_dynamic();

            serial_print("PIT ticks: ");
            print_number(timer_get_ticks());
            serial_print(" | uptime: ");
            print_number(seconds);
            serial_print(" seconds\r\n");

            char rtc_time[9];
            char rtc_date[9];

            if (timer_read_rtc(rtc_time, rtc_date)) {
                gui_set_clock(rtc_time, rtc_date);
                gui_update_clock();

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
