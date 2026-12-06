#include <stdint.h>
#include <limine.h>
#include "framebuffer.h"
#include "virtio_gpu.h"

static volatile struct limine_framebuffer *active_fb = 0;
static struct limine_framebuffer driver_framebuffer;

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
    if(virtio_gpu_active())virtio_gpu_present();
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

int framebuffer_set_rgb32(volatile void *address, unsigned width, unsigned height)
{
    if (!address || !width || !height || width > BACK_MAX_WIDTH || height > BACK_MAX_HEIGHT ||
        frame_depth)
        return 0;

    driver_framebuffer.address = (void *)address;
    driver_framebuffer.width = width;
    driver_framebuffer.height = height;
    driver_framebuffer.pitch = width * 4u;
    driver_framebuffer.bpp = 32;
    driver_framebuffer.memory_model = 1;
    driver_framebuffer.red_mask_size = driver_framebuffer.green_mask_size =
        driver_framebuffer.blue_mask_size = 8;
    driver_framebuffer.red_mask_shift = 16;
    driver_framebuffer.green_mask_shift = 8;
    driver_framebuffer.blue_mask_shift = 0;
    active_fb = &driver_framebuffer;
    dirty = 0;
    back_ready = 1;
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

/* Blend independent red/blue and green lanes with eight fractional bits. */
static uint32_t mix_rgb(uint32_t a, uint32_t b, unsigned fraction)
{
    unsigned inverse = 256 - fraction;
    uint32_t rb = (((a & 0xff00ffu) * inverse + (b & 0xff00ffu) * fraction)
                   >> 8) & 0xff00ffu;
    uint32_t g = (((a & 0x00ff00u) * inverse + (b & 0x00ff00u) * fraction)
                  >> 8) & 0x00ff00u;
    return rb | g;
}

static uint32_t expand_rgb565(uint16_t value)
{
    unsigned r = value >> 11;
    unsigned g = (value >> 5) & 63;
    unsigned b = value & 31;
    return ((r << 3 | r >> 2) << 16) |
           ((g << 2 | g >> 4) << 8) |
            (b << 3 | b >> 2);
}

static const uint16_t *image_sample_row(const uint16_t *pixels, int width, int y)
{
    return pixels + (uint64_t)y * width;
}

void framebuffer_draw_rgb565(int x, int y, int w, int h,
                             const uint16_t *pixels, int source_w, int source_h,
                             uint32_t matte)
{
    if (!active_fb || w <= 0 || h <= 0 || source_w <= 0 || source_h <= 0 || !pixels)
        return;

    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int64_t right = (int64_t)x + w;
    int64_t bottom = (int64_t)y + h;
    int x1 = right < (int64_t)active_fb->width ? (int)right : (int)active_fb->width;
    int y1 = bottom < (int64_t)active_fb->height ? (int)bottom : (int)active_fb->height;
    if (x0 >= x1 || y0 >= y1)
        return;

    int deferred = back_ready && frame_depth > 0;
    int native_rgb = active_fb->red_mask_size == 8 && active_fb->red_mask_shift == 16 &&
                     active_fb->green_mask_size == 8 && active_fb->green_mask_shift == 8 &&
                     active_fb->blue_mask_size == 8 && active_fb->blue_mask_shift == 0;
    uint64_t dx = ((uint64_t)(source_w - 1) << 16) / (w > 1 ? w - 1 : 1);
    uint64_t dy = ((uint64_t)(source_h - 1) << 16) / (h > 1 ? h - 1 : 1);
    unsigned fade_x = (unsigned)w / 9 + 1;
    unsigned fade_top = (unsigned)h / 12 + 1;
    unsigned fade_bottom = (unsigned)h / 42 + 1;
    uint64_t sample_y = ((int64_t)y0 - y) * dy;

    for (int py = y0; py < y1; py++, sample_y += dy) {
        int sy = (int)(sample_y >> 16);
        unsigned fy = (sample_y >> 8) & 255;
        const uint16_t *upper = image_sample_row(pixels, source_w, sy);
        const uint16_t *lower = sy + 1 < source_h ? upper + source_w : upper;
        volatile uint32_t *front = front_row(py);
        uint32_t *back = back_ready ? back_pixels + (uint64_t)py * active_fb->width : 0;

        unsigned top = (unsigned)(py - y);
        unsigned bottom_gap = (unsigned)(bottom - 1 - py);
        unsigned vertical_alpha = top < fade_top ? top * 256 / fade_top : 256;
        if (bottom_gap < fade_bottom)
            vertical_alpha = vertical_alpha * bottom_gap / fade_bottom;

        uint64_t sample_x = ((int64_t)x0 - x) * dx;
        for (int px = x0; px < x1; px++, sample_x += dx) {
            int sx = (int)(sample_x >> 16);
            int next = sx + 1 < source_w ? sx + 1 : sx;
            unsigned fx = (sample_x >> 8) & 255;
            uint32_t a = mix_rgb(expand_rgb565(upper[sx]), expand_rgb565(upper[next]), fx);
            uint32_t b = mix_rgb(expand_rgb565(lower[sx]), expand_rgb565(lower[next]), fx);
            uint32_t color = mix_rgb(a, b, fy);

            unsigned left = (unsigned)(px - x);
            unsigned right_gap = (unsigned)(right - 1 - px);
            unsigned edge = left < right_gap ? left : right_gap;
            unsigned alpha = edge < fade_x ? vertical_alpha * edge / fade_x : vertical_alpha;
            if (alpha < 256)
                color = mix_rgb(matte, color, alpha);
            uint32_t pixel = native_rgb ? color : make_pixel(color);

            if (back)
                back[px] = pixel;
            if (!deferred)
                front[px] = pixel;
        }
    }

    if (deferred)
        mark_dirty(x0, y0, x1, y1);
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
