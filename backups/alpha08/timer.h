
#ifndef DEVIL_TIMER_H
#define DEVIL_TIMER_H

#include <stdint.h>

void timer_init(void);
uint64_t timer_get_ticks(void);
uint64_t timer_get_seconds(void);
void timer_irq_handler(void);

#endif
