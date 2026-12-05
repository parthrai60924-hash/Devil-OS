#ifndef DEVIL_MMIO_H
#define DEVIL_MMIO_H

#include <stdint.h>

/* Boot-time mapping, within a dedicated uncached virtual region. */
volatile void *mmio_map_boot_window(uint64_t physical, unsigned length);

#endif
