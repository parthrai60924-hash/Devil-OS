#ifndef DEVIL_INTEL_MMIO_H
#define DEVIL_INTEL_MMIO_H
#include "pci.h"
typedef struct { uint64_t physical; volatile void *base; unsigned length; unsigned generation; } intel_mmio_window;
enum { INTEL_MMIO_PAGE=4096, INTEL_MMIO_REG_BYTES=2*1024*1024 };
/* Boot only. Map the 2 MiB register portion of BAR0 on explicitly allowed
 * Gen6-Gen9 devices; excludes the separate GTT range; no register access, bus mastering or power-domain activation. */
int intel_mmio_init(const pci_device_t *, intel_mmio_window *);
typedef enum { INTEL_PIPECONF_A, INTEL_PIPECONF_B, INTEL_PIPECONF_C } intel_display_reg;
int intel_mmio_reg_offset(unsigned generation,intel_display_reg,unsigned *);
/* Caller must already own the device and hold the required display power
 * domain. No implicit wake, register writes, or GT access. */
int intel_mmio_display_read(const intel_mmio_window *,intel_display_reg,int display_power_held,uint32_t *);
#endif
