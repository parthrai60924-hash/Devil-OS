#ifndef DEVIL_TIMER_H
#define DEVIL_TIMER_H

#include <stdint.h>

void timer_init(void);
/* Preserve bootloader LAPIC configuration in opt-in MP mode. */
void timer_init_mp(void);
uint64_t *timer_irq_handler(uint64_t *frame);

uint64_t timer_get_ticks(void);
uint64_t timer_get_seconds(void);
void timer_use_hpet(volatile const uint64_t *counter, uint32_t period_fs);
int timer_uses_hpet(void);
int timer_enable_ioapic(uint32_t local_base, uint32_t io_base, uint32_t gsi_base,
                        uint32_t timer_gsi, unsigned flags);
int timer_uses_ioapic(void);

/* Read the CMOS real-time clock. */
int timer_read_rtc(char *time_text, char *date_text);

uint64_t timer_monotonic_ticks(void);
#endif
