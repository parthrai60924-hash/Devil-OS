#ifndef DEVIL_DHCP_H
#define DEVIL_DHCP_H

#include <stdint.h>

typedef struct {
    uint32_t address;
    uint32_t netmask;
    uint32_t gateway;
    uint32_t dns;
    uint32_t server;
    uint32_t lease_seconds;
} dhcp_lease_t;

int dhcp_acquire(dhcp_lease_t *lease);

#endif
