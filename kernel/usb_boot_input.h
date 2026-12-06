#ifndef DEVIL_USB_BOOT_INPUT_H
#define DEVIL_USB_BOOT_INPUT_H
#include <stddef.h>
#include <stdint.h>
typedef void (*usb_boot_key_fn)(void *, uint8_t, int);
typedef void (*usb_boot_mouse_fn)(void *, int, int, uint8_t);
typedef struct { uint8_t modifiers; uint8_t keys[6]; } usb_boot_keyboard_t;
void usb_boot_keyboard_reset(usb_boot_keyboard_t *, usb_boot_key_fn, void *);
int usb_boot_keyboard_report(usb_boot_keyboard_t *, const uint8_t *, size_t, usb_boot_key_fn, void *);
int usb_boot_mouse_report(const uint8_t *, size_t, usb_boot_mouse_fn, void *);
#endif
