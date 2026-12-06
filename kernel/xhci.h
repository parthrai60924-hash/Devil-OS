#ifndef DEVIL_XHCI_H
#define DEVIL_XHCI_H
#include <stdint.h>

void xhci_init(int enabled);
const char *xhci_status(void);
unsigned xhci_port_count(void);
int xhci_port_connected(unsigned port);

void xhci_poll(void);
/* Serialized main-loop calls; DMA is internal. Returns 1 on success. */
unsigned xhci_device_count(void);
int xhci_device_info(unsigned slot,unsigned *speed,unsigned *root_port,unsigned *route);
int xhci_control_transfer(unsigned slot,unsigned request_type,unsigned request,unsigned value,unsigned index,void *data,unsigned length,unsigned *actual);
/* Switch one configured interface and atomically replace its xHCI endpoints.
 * Calls must be serialized in the main loop, like the transfer APIs. */
int xhci_set_interface(unsigned slot,unsigned interface_number,unsigned alternate_setting);
int xhci_bulk_transfer(unsigned slot,unsigned endpoint_address,void *data,unsigned length,unsigned *actual);

int xhci_interrupt_transfer(unsigned slot,unsigned endpoint_address,void *data,unsigned length,unsigned *actual);
/* Single packet per service interval, no streams or continuous scheduling. */
int xhci_isochronous_transfer(unsigned slot,unsigned endpoint_address,void *data,unsigned length,unsigned *actual);

/* Raw printer protocols 1 and 2. Pass the returned USB addresses to
 * xhci_bulk_transfer; a unidirectional printer has no IN address. */
int xhci_printer_endpoints(unsigned slot,unsigned iface,unsigned *out,unsigned *in);
int xhci_printer_device_id(unsigned slot,unsigned iface,char *id,unsigned capacity);
int xhci_printer_status(unsigned slot,unsigned iface,uint8_t *status);

/* Read-only Full/High/SuperSpeed BOT LUN0, 512-byte sectors; caller supplies 512 bytes. */
int xhci_storage_capacity(unsigned slot,uint32_t *last_lba);
/* 1–8 sectors, caller supplies count * 512 bytes. */
int xhci_storage_read_blocks(unsigned slot,uint32_t lba,unsigned count,void *sectors);
int xhci_storage_read_sector(unsigned slot,uint32_t lba,void *sector);
int xhci_storage_identity(unsigned slot,uint64_t *generation,uint32_t *last_lba);
int xhci_storage_first(unsigned *slot,uint64_t *generation,uint32_t *last_lba);
#endif
