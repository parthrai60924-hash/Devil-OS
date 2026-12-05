#ifndef DEVIL_KEYBOARD_H
#define DEVIL_KEYBOARD_H

#include <stdint.h>

#define KEY_UP       ((char)1)
#define KEY_DOWN     ((char)2)
#define KEY_PAGEUP   ((char)3)
#define KEY_PAGEDOWN ((char)4)

void keyboard_init(void);
char keyboard_poll(void);

#endif
