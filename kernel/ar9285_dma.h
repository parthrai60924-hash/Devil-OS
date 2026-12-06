#ifndef DEVIL_AR9285_DMA_H
#define DEVIL_AR9285_DMA_H
#include <stdint.h>
#include <stddef.h>
/* AR9002 legacy descriptors. Offline construction and completion decoding.
 * No ownership transfer or DMA enablement by these functions. */
typedef struct {volatile uint32_t word[24];} ar9285_desc;
int ar9285_rx_prepare(ar9285_desc *,uint64_t buffer,uint64_t next,unsigned capacity);
int ar9285_tx_prepare(ar9285_desc *,uint64_t buffer,unsigned length,unsigned rate,unsigned tries,unsigned calibrated_power,unsigned duration);
int ar9285_rx_result(const ar9285_desc *,unsigned capacity,unsigned *length);
int ar9285_tx_result(const ar9285_desc *);
int ar9285_channel_word(unsigned channel,uint32_t previous,uint32_t *word,unsigned *mhz);
#endif
