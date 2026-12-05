
#ifndef DEVIL_INTERRUPTS_H
#define DEVIL_INTERRUPTS_H

#include <stdint.h>

void interrupts_init(void);
void interrupt_handler(uint64_t vector, uint64_t error_code, uint64_t rip);
int interrupts_is_ready(void);

#endif
