#include "boot_screen.h"
#include "framebuffer.h"
#include "devil_brand_rgb565.h"

#define TRACK_COLOR 0x14253bu
#define LOADING_COLOR 0x21bfffU

static int bar_x, bar_y, bar_width;
static unsigned progress;

void devil_brand_draw(int center_x, int top, int max_width, int max_height)
{
    int width = max_width;
    int height = width * DEVIL_BRAND_HEIGHT / DEVIL_BRAND_WIDTH;
    if (height > max_height) {
        height = max_height;
        width = height * DEVIL_BRAND_WIDTH / DEVIL_BRAND_HEIGHT;
    }
    framebuffer_draw_rgb565(center_x - width / 2, top, width, height,
                             devil_brand, DEVIL_BRAND_WIDTH, DEVIL_BRAND_HEIGHT,
                             DEVIL_ART_BACKGROUND);
}

void boot_screen_init(void)
{
    int width = (int)framebuffer_width();
    int height = (int)framebuffer_height();

    progress = 0;
    bar_width = width < 560 ? width / 2 : 280;
    bar_x = (width - bar_width) / 2;
    bar_y = height * 3 / 4;

    framebuffer_frame_begin();
    framebuffer_draw_rect(0, 0, width, height, DEVIL_ART_BACKGROUND);
    int logo_width = width < 840 ? width / 2 : 420;
    devil_brand_draw(width / 2, height / 4, logo_width, height * 2 / 5);
    framebuffer_draw_rect(bar_x, bar_y, bar_width, 6, TRACK_COLOR);
    framebuffer_frame_end();
}

void boot_screen_progress(unsigned percent)
{
    if (percent > 100)
        percent = 100;
    if (percent <= progress)
        return;

    int left = bar_width * progress / 100;
    int right = bar_width * percent / 100;
    framebuffer_frame_begin();
    framebuffer_draw_rect(bar_x + left, bar_y, right - left, 6, LOADING_COLOR);
    framebuffer_frame_end();
    progress = percent;
}

void boot_screen_animate(unsigned tick)
{
    int filled = bar_width * progress / 100;
    if (filled < 22)
        return;

    int left = (tick * 5u) % (filled - 20);
    framebuffer_frame_begin();
    framebuffer_draw_rect(bar_x, bar_y, filled, 6, LOADING_COLOR);
    framebuffer_draw_rect(bar_x + left, bar_y + 1, 20, 4, 0x59d9ff);
    framebuffer_draw_rect(bar_x + left + 6, bar_y + 1, 8, 4, 0xa1efff);
    framebuffer_frame_end();
}

void boot_screen_finish(void)
{
    boot_screen_progress(100);
    framebuffer_frame_begin();
    framebuffer_draw_rect(bar_x, bar_y, bar_width, 6, LOADING_COLOR);
    framebuffer_frame_end();
}
