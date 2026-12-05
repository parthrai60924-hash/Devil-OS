#include <stdint.h>
#include "framebuffer.h"
#include "boot_screen.h"

#define BS_BG       0x080D19u
#define BS_PANEL    0x101B2Du
#define BS_PANEL2   0x14243Au
#define BS_CYAN     0x00D9FFu
#define BS_WHITE    0xEAF5FFu
#define BS_MUTED    0x8297B0u
#define BS_GREEN    0x35E69Au
#define BS_ORANGE   0xFFB454u
#define BS_TRACK    0x26374Du

#define HISTORY_MAX 8
#define STAGE_SIZE  32
#define DETAIL_SIZE 72

static int screen_w;
static int screen_h;
static int progress_value;
static int finished;
static int history_count;

static char stages[HISTORY_MAX][STAGE_SIZE];
static char details[HISTORY_MAX][DETAIL_SIZE];
static uint8_t statuses[HISTORY_MAX];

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

static const uint8_t *glyph_for(char c) {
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

static char upper_char(char c) {
    if (c >= 'a' && c <= 'z')
        return (char)(c - 'a' + 'A');
    return c;
}

static void copy_text(char *dst, int capacity, const char *src) {
    int i = 0;

    if (!src)
        src = "";

    while (i < capacity - 1 && src[i]) {
        dst[i] = upper_char(src[i]);
        i++;
    }

    dst[i] = '\0';
}

static void draw_char(int x, int y, char c,
                      uint32_t color, int scale) {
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

static void draw_text(int x, int y, const char *s,
                      uint32_t color, int scale, int max_width) {
    if (!s || scale < 1)
        return;

    int used = 0;

    while (*s && used + 6 * scale <= max_width) {
        draw_char(x, y, *s, color, scale);
        x += 7 * scale;
        used += 7 * scale;
        s++;
    }
}

static void draw_centered(int y, const char *s,
                          uint32_t color, int scale) {
    int length = 0;

    if (!s)
        return;

    while (s[length])
        length++;

    int width = length * 7 * scale - scale;
    int x = (screen_w - width) / 2;

    if (x < 4)
        x = 4;

    draw_text(x, y, s, color, scale, screen_w - x);
}

static void draw_number(int x, int y, int number,
                        uint32_t color) {
    char buf[4];
    int n = 0;

    if (number >= 100) {
        buf[n++] = '1';
        buf[n++] = '0';
        buf[n++] = '0';
    } else if (number >= 10) {
        buf[n++] = (char)('0' + number / 10);
        buf[n++] = (char)('0' + number % 10);
    } else {
        buf[n++] = (char)('0' + number);
    }

    buf[n] = '\0';
    draw_text(x, y, buf, color, 1, 40);
}

static void render(void) {
    if (screen_w < 200 || screen_h < 200)
        return;

    int margin = 24;
    int panel_x = margin;
    int panel_y = margin;
    int panel_w = screen_w - margin * 2;
    int panel_h = screen_h - margin * 2;

    if (panel_w < 120 || panel_h < 120)
        return;

    int content_x = panel_x + 24;
    int content_w = panel_w - 48;

    framebuffer_frame_begin();

    framebuffer_draw_rect(
        0, 0, screen_w, screen_h, BS_BG
    );

    framebuffer_draw_rect(
        panel_x, panel_y, panel_w, panel_h, BS_PANEL
    );

    framebuffer_draw_rect(
        panel_x, panel_y, panel_w, 4, BS_CYAN
    );

    draw_text(
        content_x, panel_y + 24,
        "DEVIL OS",
        BS_WHITE, 3, content_w
    );

    draw_text(
        content_x, panel_y + 57,
        "ALPHA 3.8 SYSTEM STARTUP",
        BS_CYAN, 1, content_w
    );

    draw_text(
        content_x, panel_y + 91,
        finished ? "SYSTEM READY" : "INITIALIZING SYSTEM",
        finished ? BS_GREEN : BS_WHITE,
        2, content_w
    );

    int progress_y = panel_y + 139;

    draw_text(
        content_x, progress_y,
        "BOOT PROGRESS",
        BS_MUTED, 1, content_w
    );

    int bar_y = progress_y + 22;
    int bar_h = 10;

    framebuffer_draw_rect(
        content_x, bar_y, content_w, bar_h, BS_TRACK
    );

    int fill_w = (content_w * progress_value) / 100;

    if (fill_w > 0) {
        framebuffer_draw_rect(
            content_x, bar_y, fill_w, bar_h,
            finished ? BS_GREEN : BS_CYAN
        );
    }

    draw_number(
        content_x, bar_y + 19,
        progress_value, BS_WHITE
    );

    int history_y = bar_y + 52;

    draw_text(
        content_x, history_y,
        "STARTUP COMPONENTS",
        BS_CYAN, 1, content_w
    );

    int row_y = history_y + 25;
    int footer_y = panel_y + panel_h - 48;
    int row_height = 25;
    int available_rows = (footer_y - row_y - 24) / row_height;

    if (available_rows < 0)
        available_rows = 0;
    if (available_rows > 6)
        available_rows = 6;

    int visible = history_count;
    if (visible > available_rows)
        visible = available_rows;

    int first = history_count - visible;

    for (int i = first; i < history_count; i++) {
        int y = row_y + (i - first) * row_height;

        uint32_t state_color =
            statuses[i] ? BS_GREEN : BS_ORANGE;

        framebuffer_draw_rect(
            content_x, y - 4,
            content_w, row_height - 2,
            BS_PANEL2
        );

        framebuffer_draw_rect(
            content_x, y - 4,
            3, row_height - 2,
            state_color
        );

        draw_text(
            content_x + 12, y,
            stages[i],
            BS_WHITE, 1, content_w - 100
        );

        draw_text(
            content_x + content_w - 72, y,
            statuses[i] ? "OK" : "WARN",
            state_color, 1, 65
        );
    }

    if (history_count > 0) {
        draw_text(
            content_x, footer_y,
            details[history_count - 1],
            BS_MUTED, 1, content_w
        );
    }

    framebuffer_frame_end();
}

void boot_screen_init(void) {
    screen_w = (int)framebuffer_width();
    screen_h = (int)framebuffer_height();

    progress_value = 0;
    finished = 0;
    history_count = 0;

    for (int i = 0; i < HISTORY_MAX; i++) {
        stages[i][0] = '\0';
        details[i][0] = '\0';
        statuses[i] = 1;
    }

    render();
}

void boot_screen_step(const char *stage,
                      const char *detail,
                      int success,
                      int progress) {
    if (finished || screen_w <= 0 || screen_h <= 0)
        return;

    if (progress < 0)
        progress = 0;
    if (progress > 100)
        progress = 100;
    if (progress < progress_value)
        progress = progress_value;

    progress_value = progress;

    if (history_count >= HISTORY_MAX) {
        for (int i = 1; i < HISTORY_MAX; i++) {
            for (int j = 0; j < STAGE_SIZE; j++)
                stages[i - 1][j] = stages[i][j];

            for (int j = 0; j < DETAIL_SIZE; j++)
                details[i - 1][j] = details[i][j];

            statuses[i - 1] = statuses[i];
        }

        history_count = HISTORY_MAX - 1;
    }

    int index = history_count++;

    copy_text(stages[index], STAGE_SIZE, stage);
    copy_text(details[index], DETAIL_SIZE, detail);

    statuses[index] = success ? 1 : 0;

    render();
}

void boot_screen_finish(void) {
    if (screen_w <= 0 || screen_h <= 0)
        return;

    progress_value = 100;
    finished = 1;

    if (history_count >= HISTORY_MAX) {
        for (int i = 1; i < HISTORY_MAX; i++) {
            for (int j = 0; j < STAGE_SIZE; j++)
                stages[i - 1][j] = stages[i][j];

            for (int j = 0; j < DETAIL_SIZE; j++)
                details[i - 1][j] = details[i][j];

            statuses[i - 1] = statuses[i];
        }

        history_count = HISTORY_MAX - 1;
    }

    copy_text(
        stages[history_count], STAGE_SIZE, "SYSTEM READY"
    );

    copy_text(
        details[history_count], DETAIL_SIZE,
        "ALL STARTUP STEPS COMPLETED"
    );

    statuses[history_count] = 1;
    history_count++;

    render();
}
