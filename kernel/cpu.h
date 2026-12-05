

#ifndef DEVIL_CPU_H
#define DEVIL_CPU_H

#include <stdint.h>

const char *cpu_get_vendor(void);
const char *cpu_get_brand(void);
uint32_t cpu_get_logical_processors(void);
void cpu_print_vendor(void);

#endif
