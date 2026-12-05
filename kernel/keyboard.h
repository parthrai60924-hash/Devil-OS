#ifndef DEVIL_KEYBOARD_H
#define DEVIL_KEYBOARD_H

#include <stdint.h>

#define KEY_UP       ((char)1)
#define KEY_DOWN     ((char)2)
#define KEY_PAGEUP   ((char)3)
#define KEY_PAGEDOWN ((char)4)
#define KEY_LEFT     ((char)5)
#define KEY_RIGHT    ((char)6)
#define KEY_HOME     ((char)7)
#define KEY_END      ((char)11)
#define KEY_DELETE   ((char)12)

void keyboard_init(void);
char keyboard_poll(void);

#endif
