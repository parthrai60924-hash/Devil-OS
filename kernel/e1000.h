#ifndef DEVIL_E1000_H
#define DEVIL_E1000_H

#include "pci.h"

int e1000_init(const pci_device_t *device);
const uint8_t *e1000_mac(void);
int e1000_send(const uint8_t *data, unsigned length);
unsigned e1000_receive(uint8_t *data, unsigned capacity);

#endif
