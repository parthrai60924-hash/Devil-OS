#ifndef DEVIL_XHCI_H
#define DEVIL_XHCI_H

void xhci_init(int enabled);
const char *xhci_status(void);
unsigned xhci_port_count(void);
int xhci_port_connected(unsigned port);

void xhci_poll(void);
/* Serialized main-loop calls; DMA is internal. Returns 1 on success. */
unsigned xhci_device_count(void);
int xhci_device_info(unsigned slot,unsigned *speed,unsigned *root_port,unsigned *route);
int xhci_control_transfer(unsigned slot,unsigned request_type,unsigned request,unsigned value,unsigned index,void *data,unsigned length,unsigned *actual);
int xhci_bulk_transfer(unsigned slot,unsigned endpoint_address,void *data,unsigned length,unsigned *actual);

int xhci_interrupt_transfer(unsigned slot,unsigned endpoint_address,void *data,unsigned length,unsigned *actual);
/* Single packet per service interval, no streams or continuous scheduling. */
int xhci_isochronous_transfer(unsigned slot,unsigned endpoint_address,void *data,unsigned length,unsigned *actual);

#endif
