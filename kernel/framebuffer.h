#ifndef DEVIL_FRAMEBUFFER_H
#define DEVIL_FRAMEBUFFER_H

#include <stdint.h>

int framebuffer_init(void);
int framebuffer_set_rgb32(volatile void *address, unsigned width, unsigned height);

void framebuffer_draw_rect(int x, int y, int w, int h,
                           uint32_t color);

void framebuffer_draw_rgb565(int x, int y, int w, int h,
                             const uint16_t *pixels, int source_w, int source_h,
                             uint32_t matte);

uint64_t framebuffer_width(void);
uint64_t framebuffer_height(void);

uint32_t framebuffer_read_pixel(int x, int y);
void framebuffer_write_pixel(int x, int y, uint32_t pixel);

/* Drawing between begin and end is shown on screen only at the end. */
void framebuffer_frame_begin(void);
void framebuffer_frame_end(void);

#endif
