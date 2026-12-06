#include <stdint.h>
#include "keyboard.h"
#include "usb_desktop_input.h"

static inline uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}




static int left_shift = 0;
static int right_shift = 0;
static int caps_lock = 0;
static int extended_pressed = 0;

static int shift_active(void)
{
    return left_shift || right_shift;
}

void keyboard_init(void)
{
    left_shift = 0;
    right_shift = 0;
    caps_lock = 0;
    extended_pressed = 0;

    while (inb(0x64) & 1)
        (void)inb(0x60);
}

char keyboard_poll(void)
{
    char usb = usb_desktop_poll_key();
    if (usb) return usb;
    uint8_t status = inb(0x64);

    if (!(status & 1) || (status & 0x20))
        return 0;

    uint8_t code = inb(0x60);
    if (status & 0xc0) {
        extended_pressed = 0;
        left_shift = right_shift = 0;
        return 0;
    }

    if (code == 0xE0) {
        extended_pressed = 1;
        return 0;
    }

    if (extended_pressed) {
        extended_pressed = 0;

        if (code & 0x80)
            return 0;

        switch (code) {
            case 0x48: return KEY_UP;
            case 0x50: return KEY_DOWN;
            case 0x49: return KEY_PAGEUP;
            case 0x51: return KEY_PAGEDOWN;
            case 0x4B: return KEY_LEFT;
            case 0x4D: return KEY_RIGHT;
            case 0x47: return KEY_HOME;
            case 0x4F: return KEY_END;
            case 0x53: return KEY_DELETE;
            case 0x35: return '/';
            case 0x37: return '*';
            default: return 0;
        }
    }

    if (code == 0x2A) {
        left_shift = 1;
        return 0;
    }

    if (code == 0x36) {
        right_shift = 1;
        return 0;
    }

    if (code == 0xAA) {
        left_shift = 0;
        return 0;
    }

    if (code == 0xB6) {
        right_shift = 0;
        return 0;
    }

    if (code & 0x80)
        return 0;

    if (code == 0x3A) {
        caps_lock = !caps_lock;
        return 0;
    }

    int shifted = shift_active();
    int uppercase = shifted != caps_lock;

    switch (code) {
        case 0x01: return 27;
        case 0x0F: return '\t';
        case 0x1C: return '\n';
        case 0x0E: return '\b';
        case 0x39: return ' ';

        case 0x02: return shifted ? '!' : '1';
        case 0x03: return shifted ? '@' : '2';
        case 0x04: return shifted ? '#' : '3';
        case 0x05: return shifted ? '$' : '4';
        case 0x06: return shifted ? '%' : '5';
        case 0x07: return shifted ? '^' : '6';
        case 0x08: return shifted ? '&' : '7';
        case 0x09: return shifted ? '*' : '8';
        case 0x0A: return shifted ? '(' : '9';
        case 0x0B: return shifted ? ')' : '0';

        case 0x0C: return shifted ? '_' : '-';
        case 0x37: return '*';
        case 0x4A: return '-';
        case 0x0D: return shifted ? '+' : '=';
        case 0x1A: return shifted ? '{' : '[';
        case 0x1B: return shifted ? '}' : ']';
        case 0x2B: return shifted ? '|' : '\\';

        case 0x27: return shifted ? ':' : ';';
        case 0x28: return shifted ? '"' : '\'';
        case 0x33: return shifted ? '<' : ',';
        case 0x34: return shifted ? '>' : '.';
        case 0x35: return shifted ? '?' : '/';
        case 0x29: return shifted ? '~' : '`';

        case 0x10: return uppercase ? 'Q' : 'q';
        case 0x11: return uppercase ? 'W' : 'w';
        case 0x12: return uppercase ? 'E' : 'e';
        case 0x13: return uppercase ? 'R' : 'r';
        case 0x14: return uppercase ? 'T' : 't';
        case 0x15: return uppercase ? 'Y' : 'y';
        case 0x16: return uppercase ? 'U' : 'u';
        case 0x17: return uppercase ? 'I' : 'i';
        case 0x18: return uppercase ? 'O' : 'o';
        case 0x19: return uppercase ? 'P' : 'p';

        case 0x1E: return uppercase ? 'A' : 'a';
        case 0x1F: return uppercase ? 'S' : 's';
        case 0x20: return uppercase ? 'D' : 'd';
        case 0x21: return uppercase ? 'F' : 'f';
        case 0x22: return uppercase ? 'G' : 'g';
        case 0x23: return uppercase ? 'H' : 'h';
        case 0x24: return uppercase ? 'J' : 'j';
        case 0x25: return uppercase ? 'K' : 'k';
        case 0x26: return uppercase ? 'L' : 'l';

        case 0x2C: return uppercase ? 'Z' : 'z';
        case 0x2D: return uppercase ? 'X' : 'x';
        case 0x2E: return uppercase ? 'C' : 'c';
        case 0x2F: return uppercase ? 'V' : 'v';
        case 0x30: return uppercase ? 'B' : 'b';
        case 0x31: return uppercase ? 'N' : 'n';
        case 0x32: return uppercase ? 'M' : 'm';

        default: return 0;
    }
}
