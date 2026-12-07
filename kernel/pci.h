#ifndef DEVIL_PCI_H
#define DEVIL_PCI_H

#include <stdint.h>

typedef struct {
    uint8_t bus;
    uint8_t slot;
    uint8_t function;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t interface;
    uint8_t revision;
    uint8_t header_type;
} pci_device_t;

enum { PCI_DESCRIPTION_SIZE = 80 };

void pci_probe(void);
uint32_t pci_config_read32(const pci_device_t *, unsigned);
uint16_t pci_io_bar(const pci_device_t *, unsigned);
uint16_t pci_io_bar0(const pci_device_t *device);
uint64_t pci_mmio_bar(const pci_device_t *device, unsigned index);
uint64_t pci_mmio_bar0(const pci_device_t *device);
uint16_t pci_read_command(const pci_device_t *device);
void pci_write_command(const pci_device_t *device, uint16_t command);
unsigned pci_device_count(void);
unsigned pci_omitted_count(void);
const pci_device_t *pci_device_get(unsigned index);
void pci_format_device(const pci_device_t *device, char out[PCI_DESCRIPTION_SIZE]);

uint64_t pci_inactive_mem_bar32_size(const pci_device_t *,unsigned);
uint64_t pci_active_ea_bar32_size(const pci_device_t *,unsigned);
void pci_register_ecam(uint64_t,unsigned,unsigned);
uint64_t pci_active_rebar32_size(const pci_device_t *,unsigned);
#endif
