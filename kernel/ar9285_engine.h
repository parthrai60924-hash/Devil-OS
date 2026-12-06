#ifndef DEVIL_AR9285_ENGINE_H
#define DEVIL_AR9285_ENGINE_H
#include "ar9285_dma.h"
#include "ar9285_reset.h"
/* Caller owns the initialized MAC, coherent pinned DMA memory, and PCI
 * command register. No memory may be released until stop succeeds or
 * platform reset has independently established that DMA is quiescent.
 * Serialized polling only. Does not configure RF, PCU filters or TX queues. */
typedef struct {
    ar9285_reset_io io;
    int (*bus_master)(void *,int enable);
    unsigned state;
} ar9285_engine;
enum { AR9285_DMA_OFF, AR9285_DMA_ACTIVE, AR9285_DMA_FAULT };
/* RX descriptor chain must already be initialized and remain pinned.
 * PCU receive stays blocked until the caller configures the MAC. */
int ar9285_dma_start(ar9285_engine *,uint64_t rx_descriptor);
int ar9285_dma_stop(ar9285_engine *);
#endif
