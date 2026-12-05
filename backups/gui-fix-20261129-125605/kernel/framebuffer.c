#include <stdint.h>
#include <limine.h>
#include "framebuffer.h"

static volatile struct limine_framebuffer *active_fb = 0;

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

    for (int64_t py = y0; py < y1; py++) {
        volatile uint32_t *row = (volatile uint32_t *)(
            (volatile uint8_t *)active_fb->address +
            (uint64_t)py * active_fb->pitch);

        for (int64_t px = x0; px < x1; px++)
            row[px] = value;
    }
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

    volatile uint32_t *row = (volatile uint32_t *)(
        (volatile uint8_t *)active_fb->address +
        (uint64_t)y * active_fb->pitch);

    return row[x];
}

void framebuffer_write_pixel(int x, int y, uint32_t pixel)
{
    if (!active_fb || x < 0 || y < 0 ||
        (uint64_t)x >= active_fb->width ||
        (uint64_t)y >= active_fb->height)
        return;

    volatile uint32_t *row = (volatile uint32_t *)(
        (volatile uint8_t *)active_fb->address +
        (uint64_t)y * active_fb->pitch);

    row[x] = pixel;
}
