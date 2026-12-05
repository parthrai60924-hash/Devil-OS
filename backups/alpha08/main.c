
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

    while (value > 0 && length < sizeof(reverse)) {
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
    uint64_t previous_second = UINT64_MAX;

    serial_init();

    serial_print("\r\nDEVIL OS Alpha 0.8\r\n");

    if (base_revision[2] != 0) {
        serial_print("ERROR: Limine revision unavailable\r\n");

        for (;;)
            __asm__ volatile ("cli; hlt");
    }

    serial_print("CHECKPOINT 1: IDT initialization\r\n");
    interrupts_init();

    serial_print("CHECKPOINT 2: CPU detection\r\n");
    cpu_print_vendor();

    serial_print("CHECKPOINT 3: Framebuffer initialization\r\n");

    if (!framebuffer_init()) {
        serial_print("ERROR: Framebuffer unavailable\r\n");

        for (;;)
            __asm__ volatile ("cli; hlt");
    }

    serial_print("CHECKPOINT 4: Framebuffer initialized\r\n");

    gui_init();

    serial_print("CHECKPOINT 5: GUI initialized\r\n");
    serial_print("CHECKPOINT 6: RAM detection\r\n");

    if (!memory_init())
        serial_print("WARNING: RAM information unavailable\r\n");

    keyboard_init();

    serial_print("CHECKPOINT 7: Keyboard initialized\r\n");

    shell_init();

    serial_print("CHECKPOINT 8: Shell initialized\r\n");

    timer_init();

    serial_print("CHECKPOINT 9: PIT timer configured\r\n");

    __asm__ volatile ("sti");

    serial_print("CHECKPOINT 10: Hardware interrupts enabled\r\n");
    serial_print("DEVIL OS Alpha 0.8 initialization complete.\r\n");

    for (;;) {
        char key = keyboard_poll();

        if (key)
            shell_handle_key(key);

        uint64_t current_second = timer_get_seconds();

        if (current_second != previous_second) {
            previous_second = current_second;

            gui_set_system_info(
                cpu_get_brand(),
                memory_get_usable_bytes() / (1024ULL * 1024ULL),
                timer_get_ticks(),
                current_second
            );

            gui_draw();

            serial_print("PIT uptime: ");
            print_number(current_second);
            serial_print(" seconds\r\n");
        }

        __asm__ volatile ("pause");
    }
}
