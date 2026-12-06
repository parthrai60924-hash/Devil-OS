#ifndef DEVIL_NETWORK_H
#define DEVIL_NETWORK_H

#include "dhcp.h"

void network_probe(void);
void network_init(void);
const char *network_adapter_id(void);
const char *network_status(void);
int network_dhcp(void);
const dhcp_lease_t *network_lease(void);
void network_format_ipv4(uint32_t address, char out[16]);

const uint8_t *network_mac(void);
int network_send(const uint8_t *, unsigned);
unsigned network_receive(uint8_t *, unsigned);

#endif
