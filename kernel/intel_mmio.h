#ifndef DEVIL_INTEL_MMIO_H
#define DEVIL_INTEL_MMIO_H
#include "pci.h"
typedef struct { uint64_t physical; volatile void *base; unsigned length; } intel_mmio_window;
enum { INTEL_MMIO_PAGE=4096 };
/* Boot only. Map a conservative first page of BAR0 on explicitly allowed
 * devices; no register access, bus mastering or power-domain activation. */
int intel_mmio_init(const pci_device_t *, intel_mmio_window *);
#endif
