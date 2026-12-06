#ifndef DEVIL_NETWORK_H
#define DEVIL_NETWORK_H

#include "dhcp.h"
#include "wifi_mgr.h"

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

/* Caller-owned connected Wi-Fi station; attach only when Ethernet inactive.
 * Caller must serialize calls, poll the manager, and detach before freeing it. */
int network_wifi_attach(wifi_mgr *);
/* Replace the attached station only after the candidate is authenticated.
 * A different link invalidates the DHCP lease. Serialized task context. */
int network_wifi_handover(wifi_mgr *old,wifi_mgr *candidate);
void network_wifi_detach(void);
void network_wifi_poll(uint64_t now_ms);

#endif
