#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "boot_screen.h"
#include "framebuffer.h"

enum { WIDTH = 800, HEIGHT = 600, BAR_Y = 450, BAR_WIDTH = 280, BAR_X = 260 };
static uint32_t pixels[HEIGHT][WIDTH];
static uint32_t initial[HEIGHT][WIDTH];
static unsigned frame_depth;
static unsigned artwork_draws;

uint64_t framebuffer_width(void) { return WIDTH; }
uint64_t framebuffer_height(void) { return HEIGHT; }
void framebuffer_frame_begin(void) { frame_depth++; }
void framebuffer_frame_end(void) { assert(frame_depth == 1); frame_depth--; }

void framebuffer_draw_rect(int x, int y, int w, int h, uint32_t color)
{
    assert(frame_depth == 1);
    assert(x >= 0 && y >= 0 && x + w <= WIDTH && y + h <= HEIGHT);
    for (int row = y; row < y + h; row++)
        for (int col = x; col < x + w; col++)
            pixels[row][col] = color;
}

void framebuffer_draw_rgb565(int x, int y, int w, int h,
                             const uint16_t *source, int sw, int sh, uint32_t matte)
{
    assert(source && sw > 0 && sh > 0 && matte == DEVIL_ART_BACKGROUND);
    assert(x + w / 2 == WIDTH / 2 && y + h < BAR_Y);
    artwork_draws++;
    framebuffer_draw_rect(x, y, w, h, 0xABCDEF);
}

int main(void)
{
    boot_screen_init();
    assert(artwork_draws == 1);
    memcpy(initial, pixels, sizeof(pixels));

    boot_screen_progress(25);
    assert(pixels[BAR_Y][BAR_X + 69] != initial[BAR_Y][BAR_X + 69]);
    assert(pixels[BAR_Y][BAR_X + 70] == initial[BAR_Y][BAR_X + 70]);
    boot_screen_progress(10);
    assert(pixels[BAR_Y][BAR_X + 69] != initial[BAR_Y][BAR_X + 69]);

    const uint32_t color = pixels[BAR_Y + 2][BAR_X + 8];
    boot_screen_animate(0);
    assert(pixels[BAR_Y + 2][BAR_X + 8] != color);
    uint32_t highlight = pixels[BAR_Y + 2][BAR_X + 8];
    boot_screen_animate(5);
    assert(pixels[BAR_Y + 2][BAR_X + 8] == color);
    assert(pixels[BAR_Y + 2][BAR_X + 33] == highlight);
    assert(pixels[BAR_Y + 2][BAR_X + 70] == initial[BAR_Y + 2][BAR_X + 70]);

    boot_screen_finish();
    for (int row = 0; row < HEIGHT; row++)
        for (int col = 0; col < WIDTH; col++) {
            int bar = row >= BAR_Y && row < BAR_Y + 6 &&
                      col >= BAR_X && col < BAR_X + BAR_WIDTH;
            assert((pixels[row][col] != initial[row][col]) == bar);
        }
    assert(frame_depth == 0 && artwork_draws == 1);
    puts("Boot screen passed: artwork placement and monotonic progress confined to the bar.");
}
