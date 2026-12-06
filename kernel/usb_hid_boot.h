#ifndef DEVIL_USB_HID_BOOT_H
#define DEVIL_USB_HID_BOOT_H
#include <stddef.h>
#include <stdint.h>
typedef struct { uint8_t interface_number,endpoint,interval,protocol; uint16_t max_packet; } usb_hid_boot_endpoint;
int usb_hid_boot_find(const uint8_t *,size_t,uint8_t protocol,usb_hid_boot_endpoint *);
#endif
