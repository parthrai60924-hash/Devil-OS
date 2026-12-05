#include <stdint.h>
#include <limine.h>
#include "framebuffer.h"

static volatile struct limine_framebuffer *active_fb = 0;

/* Off-screen copy of the screen, in the framebuffer's native pixel format. */
#define BACK_MAX_WIDTH  2560
#define BACK_MAX_HEIGHT 1600

static uint32_t back_pixels[BACK_MAX_WIDTH * BACK_MAX_HEIGHT];
static int back_ready = 0;
static int frame_depth = 0;

/* Bounding box of pixels waiting to be copied to the screen. */
static int dirty = 0;
static int dirty_x0, dirty_y0, dirty_x1, dirty_y1;

static volatile uint32_t *front_row(uint64_t y)
{
    return (volatile uint32_t *)(
        (volatile uint8_t *)active_fb->address + y * active_fb->pitch);
}

static void mark_dirty(int x0, int y0, int x1, int y1)
{
    if (!dirty) {
        dirty_x0 = x0; dirty_y0 = y0;
        dirty_x1 = x1; dirty_y1 = y1;
        dirty = 1;
        return;
    }

    if (x0 < dirty_x0) dirty_x0 = x0;
    if (y0 < dirty_y0) dirty_y0 = y0;
    if (x1 > dirty_x1) dirty_x1 = x1;
    if (y1 > dirty_y1) dirty_y1 = y1;
}

void framebuffer_frame_begin(void)
{
    frame_depth++;
}

void framebuffer_frame_end(void)
{
    if (frame_depth > 0)
        frame_depth--;

    if (frame_depth || !dirty || !active_fb)
        return;

    for (int y = dirty_y0; y < dirty_y1; y++) {
        volatile uint32_t *row = front_row((uint64_t)y);
        const uint32_t *source =
            &back_pixels[(uint64_t)y * active_fb->width];

        for (int x = dirty_x0; x < dirty_x1; x++)
            row[x] = source[x];
    }

    dirty = 0;
}

__attribute__((used, section(".requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

static uint32_t channel(uint8_t value, uint8_t size, uint8_t shift)
{
    if (size == 0 || size > 8 || shift >= 32)
        return 0;

    uint32_t maximum = (1u << size) - 1u;
    return (((uint32_t)value * maximum / 255u) << shift);
}

static uint32_t make_pixel(uint32_t color)
{
    return channel((uint8_t)(color >> 16),
                   active_fb->red_mask_size, active_fb->red_mask_shift)
         | channel((uint8_t)(color >> 8),
                   active_fb->green_mask_size, active_fb->green_mask_shift)
         | channel((uint8_t)color,
                   active_fb->blue_mask_size, active_fb->blue_mask_shift);
}

int framebuffer_init(void)
{
    if (!framebuffer_request.response ||
        !framebuffer_request.response->framebuffer_count)
        return 0;

    active_fb = framebuffer_request.response->framebuffers[0];

    if (!active_fb || !active_fb->address ||
        active_fb->bpp != 32 || active_fb->memory_model != 1 ||
        !active_fb->width || !active_fb->height ||
        active_fb->pitch < active_fb->width * 4 ||
        !active_fb->red_mask_size ||
        !active_fb->green_mask_size ||
        !active_fb->blue_mask_size) {
        active_fb = 0;
        return 0;
    }

    frame_depth = 0;
    dirty = 0;
    back_ready = active_fb->width <= BACK_MAX_WIDTH &&
                 active_fb->height <= BACK_MAX_HEIGHT;

    framebuffer_draw_rect(0, 0, (int)active_fb->width,
                          (int)active_fb->height, 0x101827);
    return 1;
}

void framebuffer_draw_rect(int x, int y, int w, int h, uint32_t color)
{
    if (!active_fb || w <= 0 || h <= 0)
        return;

    int64_t x0 = x, y0 = y, x1 = x0 + w, y1 = y0 + h;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int64_t)active_fb->width) x1 = active_fb->width;
    if (y1 > (int64_t)active_fb->height) y1 = active_fb->height;
    if (x0 >= x1 || y0 >= y1) return;

    uint32_t value = make_pixel(color);

    int deferred = back_ready && frame_depth > 0;

    for (int64_t py = y0; py < y1; py++) {
        if (back_ready) {
            uint32_t *back = &back_pixels[(uint64_t)py * active_fb->width];

            for (int64_t px = x0; px < x1; px++)
                back[px] = value;
        }

        if (!deferred) {
            volatile uint32_t *row = front_row((uint64_t)py);

            for (int64_t px = x0; px < x1; px++)
                row[px] = value;
        }
    }

    if (deferred)
        mark_dirty((int)x0, (int)y0, (int)x1, (int)y1);
}

uint64_t framebuffer_width(void)
{
    return active_fb ? active_fb->width : 0;
}

uint64_t framebuffer_height(void)
{
    return active_fb ? active_fb->height : 0;
}


uint32_t framebuffer_read_pixel(int x, int y)
{
    if (!active_fb || x < 0 || y < 0 ||
        (uint64_t)x >= active_fb->width ||
        (uint64_t)y >= active_fb->height)
        return 0;

    if (back_ready)
        return back_pixels[(uint64_t)y * active_fb->width + (uint64_t)x];

    return front_row((uint64_t)y)[x];
}

void framebuffer_write_pixel(int x, int y, uint32_t pixel)
{
    if (!active_fb || x < 0 || y < 0 ||
        (uint64_t)x >= active_fb->width ||
        (uint64_t)y >= active_fb->height)
        return;

    if (back_ready) {
        back_pixels[(uint64_t)y * active_fb->width + (uint64_t)x] = pixel;

        if (frame_depth > 0) {
            mark_dirty(x, y, x + 1, y + 1);
            return;
        }
    }

    front_row((uint64_t)y)[x] = pixel;
}
