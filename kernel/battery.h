#ifndef DEVIL_BATTERY_H
#define DEVIL_BATTERY_H
#include <stdint.h>
typedef struct { unsigned percent; uint16_t status; } battery_info;
/* Read only, explicit Smart Battery System controller access. No charging control. */
int battery_read(battery_info *);
#endif
