#ifndef DEVIL_RTL8139_H
#define DEVIL_RTL8139_H
#include "pci.h"
int rtl8139_init(const pci_device_t *);
const uint8_t *rtl8139_mac(void);
int rtl8139_send(const uint8_t *, unsigned);
unsigned rtl8139_receive(uint8_t *, unsigned);
#endif
