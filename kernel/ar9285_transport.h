#ifndef DEVIL_AR9285_TRANSPORT_H
#define DEVIL_AR9285_TRANSPORT_H
#include "ar9285_engine.h"
#include "ar9285_cal.h"
#include "wifi_mgr.h"
/* Caller must supply an initialized, calibrated MAC/PHY, authorized channel,
 * configured legacy queue, and distinct coherent pinned DMA allocations.
 * This transport does not perform board bring-up or regulatory authorization.
 * All operations serialized. Do not release DMA memory after a failed stop. */
typedef struct {
    ar9285_engine *engine;
    ar9285_desc *txd,*rxd;
    uint8_t *txbuf,*rxbuf;
    uint64_t txd_phys,rxd_phys,tx_phys,rx_phys;
    unsigned capacity,channel,queue,rate,tries,power,duration,active;
    ar9285_periodic_cal periodic;
    unsigned periodic_started;
} ar9285_transport;
/* Kernel-owned DMA memory; zero-initialize owner before first use.
 * Requires serialized PMM access and coherent identity DMA (no translation).
 * Release only after manager detach; failed stop retains every page. */
typedef struct {
    ar9285_transport *transport;
    uint64_t pages[4];
} ar9285_dma_memory;
int ar9285_dma_memory_allocate(ar9285_dma_memory *,ar9285_transport *,unsigned);
int ar9285_dma_memory_release(ar9285_dma_memory *);
int ar9285_transport_start(ar9285_transport *,wifi_transport *);
int ar9285_transport_stop(ar9285_transport *);
#endif
