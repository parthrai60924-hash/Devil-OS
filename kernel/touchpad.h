#ifndef DEVIL_TOUCHPAD_H
#define DEVIL_TOUCHPAD_H
#include <stdint.h>
typedef struct { uint8_t p[6];unsigned n;int x,y,contact; } touchpad_state;
void touchpad_reset(touchpad_state *);
void touchpad_sync_reset(touchpad_state *);
int touchpad_byte(touchpad_state *,uint8_t,int *,int *,uint8_t *);
#endif
