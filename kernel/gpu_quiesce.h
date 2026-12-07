#ifndef DEVIL_GPU_QUIESCE_H
#define DEVIL_GPU_QUIESCE_H
#include "pci.h"
/* Owner callbacks must be bounded, nonblocking and restore even after a
 * partially failed suspend. Only the exclusive device owner may bind them.
 * No callbacks may access BARs while PCI decoding is disabled. */
typedef struct {
    int (*suspend_display)(void *);
    int (*suspend_dma)(void *);
    int (*idle)(void *);
    int (*resume_dma)(void *);
    int (*resume_display)(void *);
    void *context;
} gpu_quiesce_ops;
int gpu_quiesce_bind(const pci_device_t *,const gpu_quiesce_ops *);
int gpu_quiesce_bar_size(const pci_device_t *,unsigned,uint64_t *);
#endif
