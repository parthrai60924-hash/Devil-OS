#ifndef DEVIL_EHCI_H
#define DEVIL_EHCI_H
/* Read-only controller and port inventory; does not claim firmware ownership. */
int ehci_probe(void);
unsigned ehci_port_count(void);
int ehci_port_connected(unsigned port);
int ehci_descriptor_test(void);
#endif
