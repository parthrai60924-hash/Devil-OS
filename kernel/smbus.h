#ifndef DEVIL_SMBUS_H
#define DEVIL_SMBUS_H
#include <stdint.h>
/* Explicit initialization and caller-serialized byte reads on supported Intel ICH controllers. */
int smbus_init(void);
int smbus_read_byte(uint8_t address,uint8_t command,uint8_t *value);
#endif
