#ifndef DEVIL_BOOT_SCREEN_H
#define DEVIL_BOOT_SCREEN_H

#define DEVIL_ART_BACKGROUND 0x030913u

void devil_brand_draw(int center_x, int top, int max_width, int max_height);
void boot_screen_init(void);
void boot_screen_progress(unsigned percent);
void boot_screen_animate(unsigned tick);
void boot_screen_finish(void);

#endif
