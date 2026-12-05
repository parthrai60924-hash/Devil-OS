#ifndef DEVIL_XHCI_H
#define DEVIL_XHCI_H

void xhci_init(int enabled);
const char *xhci_status(void);
unsigned xhci_port_count(void);
int xhci_port_connected(unsigned port);

#endif
