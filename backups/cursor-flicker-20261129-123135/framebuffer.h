#ifndef DEVIL_FRAMEBUFFER_H
#define DEVIL_FRAMEBUFFER_H

#include <stdint.h>

int framebuffer_init(void);

void framebuffer_draw_rect(int x, int y, int w, int h,
                           uint32_t color);

uint64_t framebuffer_width(void);
uint64_t framebuffer_height(void);

#endif
