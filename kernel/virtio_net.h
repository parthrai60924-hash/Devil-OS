#ifndef DEVIL_VIRTIO_NET_H
#define DEVIL_VIRTIO_NET_H
#include "pci.h"
int virtio_net_init(const pci_device_t *);
const uint8_t *virtio_net_mac(void);
int virtio_net_send(const uint8_t *,unsigned);
unsigned virtio_net_receive(uint8_t *,unsigned);
#endif
