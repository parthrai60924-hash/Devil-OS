#ifndef DEVIL_TIMER_H
#define DEVIL_TIMER_H

#include <stdint.h>

void timer_init(void);
uint64_t *timer_irq_handler(uint64_t *frame);

uint64_t timer_get_ticks(void);
uint64_t timer_get_seconds(void);

/* Read the CMOS real-time clock. */
int timer_read_rtc(char *time_text, char *date_text);

#endif
