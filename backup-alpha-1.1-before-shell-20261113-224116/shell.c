

#include <stdint.h>

#include "shell.h"
#include "gui.h"
#include "serial.h"
#include "cpu.h"
#include "memory.h"
#include "timer.h"
#include "interrupts.h"

static char command[64];
static uint32_t command_length;

static void number_to_text(uint64_t number, char *output)
{
    char reverse[24];
    uint32_t length = 0;

    if (number == 0) {
        output[0] = '0';
        output[1] = '\0';
        return;
    }

    while (number > 0 && length < sizeof(reverse)) {
        reverse[length++] = (char)('0' + number % 10);
        number /= 10;
    }

    for (uint32_t i = 0; i < length; i++)
        output[i] = reverse[length - 1 - i];

    output[length] = '\0';
}

static void format_uptime(uint64_t seconds, char *output)
{
    uint64_t hours = seconds / 3600;
    uint64_t minutes = (seconds / 60) % 60;
    uint64_t secs = seconds % 60;

    if (hours > 99)
        hours = 99;

    output[0] = (char)('0' + hours / 10);
    output[1] = (char)('0' + hours % 10);
    output[2] = ':';
    output[3] = (char)('0' + minutes / 10);
    output[4] = (char)('0' + minutes % 10);
    output[5] = ':';
    output[6] = (char)('0' + secs / 10);
    output[7] = (char)('0' + secs % 10);
    output[8] = '\0';
}

static int command_is(const char *expected)
{
    uint32_t i = 0;

    while (expected[i] && i < command_length) {
        if (command[i] != expected[i])
            return 0;

        i++;
    }

    return expected[i] == '\0' && i == command_length;
}

static void show_cpu(void)
{
    char count_text[24];

    number_to_text(cpu_get_logical_processors(), count_text);

    gui_console_add_line("CPU INFORMATION");
    gui_console_add_line(cpu_get_vendor());
    gui_console_add_line(cpu_get_brand());
    gui_console_add_line("LOGICAL PROCESSORS:");
    gui_console_add_line(count_text);
}

static void show_memory(void)
{
    char mb_text[24];

    uint64_t bytes = memory_get_usable_bytes();
    uint64_t mb = bytes / (1024ULL * 1024ULL);

    number_to_text(mb, mb_text);

    gui_console_add_line("MEMORY INFORMATION");
    gui_console_add_line("USABLE RAM MB:");
    gui_console_add_line(mb_text);
}

static void show_hardware(void)
{
    char count_text[24];
    char ram_text[24];

    number_to_text(cpu_get_logical_processors(), count_text);

    uint64_t ram_mb =
        memory_get_usable_bytes() / (1024ULL * 1024ULL);

    number_to_text(ram_mb, ram_text);

    gui_console_add_line("HARDWARE INFORMATION");
    gui_console_add_line(cpu_get_vendor());
    gui_console_add_line(cpu_get_brand());
    gui_console_add_line("LOGICAL PROCESSORS:");
    gui_console_add_line(count_text);
    gui_console_add_line("USABLE RAM MB:");
    gui_console_add_line(ram_text);
}

static void show_time(void)
{
    char time_text[16];

    format_uptime(timer_get_seconds(), time_text);

    gui_console_add_line("KERNEL UPTIME");
    gui_console_add_line(time_text);
    gui_console_add_line("HH:MM:SS SINCE BOOT");
}

static void show_uptime(void)
{
    char seconds_text[24];
    char time_text[16];

    uint64_t seconds = timer_get_seconds();

    number_to_text(seconds, seconds_text);
    format_uptime(seconds, time_text);

    gui_console_add_line("SYSTEM UPTIME");
    gui_console_add_line(time_text);
    gui_console_add_line(seconds_text);
    gui_console_add_line("SECONDS");
}

static void show_idt(void)
{
    if (interrupts_is_ready()) {
        gui_console_add_line("IDT STATUS: INSTALLED");
        gui_console_add_line("CPU EXCEPTION GATES: 32");
        gui_console_add_line("PIT IRQ0 VECTOR: 32");
    } else {
        gui_console_add_line("IDT STATUS: NOT READY");
    }
}

static void execute_command(void)
{
    command[command_length] = '\0';

    gui_console_add_line(" ");

    if (command_length)
        gui_console_add_line(command);

    if (command_is("HELP")) {
        gui_console_add_line("AVAILABLE COMMANDS:");
        gui_console_add_line("HELP INFO VERSION");
        gui_console_add_line("CPU MEMORY HARDWARE");
        gui_console_add_line("TIME UPTIME IDT");
        gui_console_add_line("CLEAR");
    }
    else if (command_is("INFO")) {
        gui_console_add_line("DEVIL OS KERNEL ACTIVE");
        gui_console_add_line("BOOTLOADER: LIMINE");
        gui_console_add_line("ARCHITECTURE: X86-64");
        gui_console_add_line("TIMER: PIT");
    }
    else if (command_is("VERSION")) {
        gui_console_add_line("DEVIL OS ALPHA 0.8");
    }
    else if (command_is("CPU")) {
        show_cpu();
    }
    else if (command_is("MEMORY")) {
        show_memory();
    }
    else if (command_is("HARDWARE")) {
        show_hardware();
    }
    else if (command_is("TIME")) {
        show_time();
    }
    else if (command_is("UPTIME")) {
        show_uptime();
    }
    else if (command_is("IDT")) {
        show_idt();
    }
    else if (command_is("CLEAR")) {
        gui_console_clear();
        gui_console_add_line("CONSOLE CLEARED");
    }
    else if (command_length == 0) {
        gui_console_add_line("READY");
    }
    else {
        gui_console_add_line("UNKNOWN COMMAND");
        gui_console_add_line("TYPE HELP");
    }

    command_length = 0;
    command[0] = '\0';

    gui_console_set_input(command);
    gui_draw();
}

void shell_init(void)
{
    command_length = 0;
    command[0] = '\0';

    gui_console_clear();
    gui_console_add_line("DEVIL OS ALPHA 0.8 SHELL");
    gui_console_add_line("TYPE HELP TO SEE COMMANDS");

    gui_console_set_input(command);
    gui_draw();

    serial_print("Shell initialization complete.\r\n");
}

void shell_handle_key(char key)
{
    if (key == '\n') {
        execute_command();
        return;
    }

    if (key == '\b') {
        if (command_length > 0) {
            command[--command_length] = '\0';
            gui_console_set_input(command);
            gui_draw();
        }
        return;
    }

    if (key >= 'a' && key <= 'z')
        key = (char)(key - 'a' + 'A');

    if (key >= 32 && key <= 90 &&
        command_length < sizeof(command) - 1) {
        command[command_length++] = key;
        command[command_length] = '\0';

        gui_console_set_input(command);
        gui_draw();
    }
}
