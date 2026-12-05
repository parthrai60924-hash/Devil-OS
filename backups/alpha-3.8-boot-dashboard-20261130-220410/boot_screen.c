#include <stdint.h>
#include "framebuffer.h"
#include "boot_screen.h"

#define BS_BG       0x07111F
#define BS_CYAN     0x00D9FF
#define BS_WHITE    0xE8F4FF
#define BS_MUTED    0x8CA4BC
#define BS_BAR_BG   0x20364C
#define BS_ACCENT   0x12334A

static int screen_w;
static int screen_h;
static int progress_value;

static const uint8_t font[36][5] = {
    {0x7E,0x11,0x11,0x11,0x7E},
    {0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x49,0x49,0x49,0x41},
    {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01},
    {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F},
    {0x7F,0x04,0x08,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E},
    {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F},
    {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},
    {0x61,0x51,0x49,0x45,0x43},
    {0x3E,0x45,0x49,0x51,0x3E},
    {0x00,0x21,0x7F,0x01,0x00},
    {0x23,0x45,0x49,0x51,0x21},
    {0x22,0x41,0x49,0x49,0x36},
    {0x0C,0x14,0x24,0x7F,0x04},
    {0x72,0x51,0x51,0x51,0x4E},
    {0x1E,0x29,0x49,0x49,0x06},
    {0x40,0x47,0x48,0x50,0x60},
    {0x36,0x49,0x49,0x49,0x36},
    {0x30,0x49,0x49,0x4A,0x3C}
};

static const uint8_t *glyph_for(char c)
{
    static const uint8_t blank[5] = {0,0,0,0,0};
    static const uint8_t dot[5] = {0,0x60,0x60,0,0};
    static const uint8_t dash[5] = {0x08,0x08,0x08,0x08,0x08};

    if (c >= 'a' && c <= 'z')
        c = (char)(c - 'a' + 'A');

    if (c >= 'A' && c <= 'Z')
        return font[c - 'A'];

    if (c >= '0' && c <= '9')
        return font[26 + c - '0'];

    if (c == '.')
        return dot;

    if (c == '-')
        return dash;

    return blank;
}

static void draw_char(int x, int y, char c,
                      uint32_t color, int scale)
{
    const uint8_t *g = glyph_for(c);

    for (int col = 0; col < 5; col++) {
        for (int row = 0; row < 7; row++) {
            if (g[col] & (1u << row)) {
                framebuffer_draw_rect(
                    x + col * scale,
                    y + row * scale,
                    scale,
                    scale,
                    color
                );
            }
        }
    }
}

static int text_width(const char *s, int scale)
{
    int count = 0;

    if (!s)
        return 0;

    while (s[count])
        count++;

    if (!count)
        return 0;

    return count * 7 * scale - scale;
}

static void draw_text(int x, int y, const char *s,
                      uint32_t color, int scale)
{
    if (!s || scale < 1)
        return;

    while (*s) {
        if (x + 5 * scale > screen_w)
            break;

        draw_char(x, y, *s, color, scale);
        x += 7 * scale;
        s++;
    }
}

static void draw_centered(int y, const char *s,
                          uint32_t color, int scale)
{
    int width = text_width(s, scale);
    int x = (screen_w - width) / 2;

    if (x < 4)
        x = 4;

    draw_text(x, y, s, color, scale);
}

static void render(void)
{
    if (screen_w <= 0 || screen_h <= 0)
        return;

    /*
     * Render the complete splash as one framebuffer frame.
     * The background is drawn first, so the back buffer is
     * fully populated before it is presented.
     */
    framebuffer_frame_begin();

    framebuffer_draw_rect(
        0, 0, screen_w, screen_h, BS_BG
    );

    int logo_scale = screen_w >= 1000 ? 4 :
                     screen_w >= 650 ? 3 : 2;

    int small_scale = screen_w >= 800 ? 2 : 1;

    int center_y = screen_h / 2;

    int logo_y = center_y - 76;
    int subtitle_y = center_y - 20;
    int loading_y = center_y + 48;
    int bar_y = center_y + 82;

    draw_centered(
        logo_y,
        "DEVIL OS",
        BS_CYAN,
        logo_scale
    );

    int accent_w = screen_w >= 500 ? 100 : 64;
    framebuffer_draw_rect(
        (screen_w - accent_w) / 2,
        logo_y + 7 * logo_scale + 12,
        accent_w,
        2,
        BS_ACCENT
    );

    draw_centered(
        subtitle_y,
        "A NEW EXPERIENCE STARTS HERE",
        BS_MUTED,
        small_scale
    );

    draw_centered(
        loading_y,
        "STARTING DEVIL OS",
        BS_WHITE,
        small_scale
    );

    int bar_w = screen_w >= 520 ? 360 : screen_w - 48;

    if (bar_w < 80)
        bar_w = 80;

    int bar_x = (screen_w - bar_w) / 2;

    if (bar_x < 0)
        bar_x = 0;

    framebuffer_draw_rect(
        bar_x, bar_y, bar_w, 7, BS_BAR_BG
    );

    int fill_w = (bar_w * progress_value) / 100;

    if (fill_w > 0) {
        framebuffer_draw_rect(
            bar_x, bar_y, fill_w, 7, BS_CYAN
        );
    }

    draw_centered(
        bar_y + 20,
        "PLEASE WAIT",
        BS_MUTED,
        1
    );

    framebuffer_frame_end();
}

void boot_screen_init(void)
{
    screen_w = (int)framebuffer_width();
    screen_h = (int)framebuffer_height();

    progress_value = 0;

    render();
}

void boot_screen_step(const char *stage,
                      const char *detail,
                      int success,
                      int progress)
{
    /*
     * Stage names and hardware details are deliberately not
     * displayed. They remain available to the serial log.
     */
    (void)stage;
    (void)detail;
    (void)success;

    if (screen_w <= 0 || screen_h <= 0)
        return;

    if (progress < 0)
        progress = 0;

    if (progress > 100)
        progress = 100;

    if (progress < progress_value)
        progress = progress_value;

    progress_value = progress;

    render();
}

void boot_screen_finish(void)
{
    boot_screen_step(0, 0, 1, 100);
}
