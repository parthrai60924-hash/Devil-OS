#ifndef DEVIL_USB_DESKTOP_INPUT_H
#define DEVIL_USB_DESKTOP_INPUT_H
#include <stddef.h>
#include <stdint.h>
/* Per-source boot input state; call from the main-thread USB poller only. */
int usb_desktop_keyboard_report(const uint8_t *,size_t);
int usb_desktop_mouse_report(const uint8_t *,size_t);
char usb_desktop_poll_key(void);
int usb_desktop_poll_mouse(int *,int *,uint8_t *);
void usb_desktop_disconnect(void);
int usb_desktop_keyboard_report_source(unsigned,const uint8_t *,size_t);
int usb_desktop_mouse_report_source(unsigned,const uint8_t *,size_t);
void usb_desktop_disconnect_source(unsigned);
#endif
