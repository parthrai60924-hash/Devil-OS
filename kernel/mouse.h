
#ifndef DEVIL_MOUSE_H
#define DEVIL_MOUSE_H

#include <stdint.h>

void mouse_set_bounds(int width, int height);
int mouse_init(int screen_width, int screen_height);
int mouse_poll(void);
int mouse_get_x(void);
int mouse_get_y(void);
uint8_t mouse_get_buttons(void);

void mouse_enable_touchpad_test(void);
#endif
