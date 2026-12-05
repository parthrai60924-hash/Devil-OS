#ifndef DEVIL_BOOT_SCREEN_H
#define DEVIL_BOOT_SCREEN_H

#include <stdint.h>

void boot_screen_init(void);
void boot_screen_step(const char *stage,
                      const char *detail,
                      int success,
                      int progress);
void boot_screen_finish(void);

#endif
