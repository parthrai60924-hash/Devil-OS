#ifndef DEVIL_AR9285_RESET_H
#define DEVIL_AR9285_RESET_H
#include <stdint.h>
typedef struct {
    void *ctx;
    uint32_t (*read)(void *,unsigned);
    void (*write)(void *,unsigned,uint32_t);
    /* Must provide a real elapsed delay, returning 0 on timeout. */
    int (*delay)(void *,unsigned microseconds);
} ar9285_reset_io;
enum { AR9285_RESET_WARM=1, AR9285_RESET_COLD=2, AR9285_RESET_POWER_ON=3 };
/* Requires exclusive ownership and PCI bus mastering disabled.
 * Does not configure PHY, channel, RF power or DMA. */
int ar9285_reset_sequence(const ar9285_reset_io *,unsigned mode);
#endif
