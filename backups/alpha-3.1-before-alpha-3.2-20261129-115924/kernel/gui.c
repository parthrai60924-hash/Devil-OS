#include <stdint.h>

#include "gui.h"
#include "framebuffer.h"
#include "scheduler.h"

#define BG          0x07111F
#define BG_BLUE     0x0B1D33
#define PANEL       0x10243A
#define PANEL_LIGHT 0x16314B
#define CYAN        0x20D9E8
#define BLUE        0x258BFF
#define WHITE       0xEAF4FF
#define MUTED       0x91A9C2
#define GREEN       0x48D597
#define BORDER      0x24415D
#define ORANGE      0xFFB454

#define CONSOLE_ROWS 64
#define CONSOLE_COLS 96

static char console_lines[CONSOLE_ROWS][CONSOLE_COLS];
static char console_input[64];
static uint32_t console_line_count = 0;
static uint32_t console_scroll_offset = 0;

static char cpu_name[64] = "CPU INFORMATION PENDING";

static uint64_t system_ram_mb = 0;
static uint64_t system_ticks = 0;
static uint64_t system_uptime = 0;
static char system_clock[9] = "--:--:--";
static char system_date[9] = "--/--/--";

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
    {0x7F,0x20,0x18,0x20,0x7F},
    {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},
    {0x61,0x51,0x49,0x45,0x43},
    {0x3E,0x51,0x49,0x45,0x3E},
    {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46},
    {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10},
    {0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30},
    {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},
    {0x06,0x49,0x49,0x29,0x1E}
};

static void rectangle(int x, int y, int w, int h,
                      uint32_t color)
{
    framebuffer_draw_rect(x, y, w, h, color);
}

static const uint8_t *glyph(char c)
{
    static const uint8_t blank[5] = {0,0,0,0,0};
    static const uint8_t colon[5] = {0,0x36,0x36,0,0};
    static const uint8_t dash[5] = {0x08,0x08,0x08,0x08,0x08};
    static const uint8_t dot[5] = {0,0x60,0x60,0,0};
    static const uint8_t slash[5] = {0x20,0x10,0x08,0x04,0x02};

    static const uint8_t at_sign[5] = {0x3E,0x41,0x5D,0x55,0x1E};
    static const uint8_t underscore[5] = {0x40,0x40,0x40,0x40,0x40};
    static const uint8_t exclamation[5] = {0,0,0x5F,0,0};
    static const uint8_t question[5] = {0x02,0x01,0x51,0x09,0x06};
    static const uint8_t hash[5] = {0x14,0x7F,0x14,0x7F,0x14};
    static const uint8_t plus[5] = {0x08,0x08,0x3E,0x08,0x08};
    static const uint8_t equal[5] = {0x14,0x14,0x14,0x14,0x14};
    static const uint8_t less[5] = {0x08,0x14,0x22,0x41,0};
    static const uint8_t greater[5] = {0,0x41,0x22,0x14,0x08};
    static const uint8_t percent[5] = {0x63,0x13,0x08,0x64,0x63};
    static const uint8_t ampersand[5] = {0x36,0x49,0x55,0x22,0x50};
    static const uint8_t asterisk[5] = {0x14,0x08,0x3E,0x08,0x14};
    static const uint8_t caret[5] = {0x04,0x02,0x01,0x02,0x04};
    static const uint8_t pipe[5] = {0,0,0x7F,0,0};
    static const uint8_t left_brace[5] = {0x08,0x36,0x41,0x41,0};
    static const uint8_t right_brace[5] = {0,0x41,0x41,0x36,0x08};
    static const uint8_t left_paren[5] = {0,0x1C,0x22,0x41,0};
    static const uint8_t right_paren[5] = {0,0x41,0x22,0x1C,0};
    static const uint8_t tilde[5] = {0x02,0x01,0x02,0x04,0x02};
    static const uint8_t quote[5] = {0,0x07,0,0x07,0};
    static const uint8_t semicolon[5] = {0,0x36,0x36,0,0x20};

    static const uint8_t lowercase_font[26][5] = {
        {0x00,0x20,0x54,0x54,0x78}, /* a */
        {0x7F,0x48,0x44,0x44,0x38}, /* b */
        {0x38,0x44,0x44,0x44,0x20}, /* c */
        {0x38,0x44,0x44,0x48,0x7F}, /* d */
        {0x38,0x54,0x54,0x54,0x18}, /* e */
        {0x08,0x7E,0x09,0x01,0x02}, /* f */
        {0x0C,0x52,0x52,0x52,0x3E}, /* g */
        {0x7F,0x08,0x04,0x04,0x78}, /* h */
        {0x00,0x44,0x7D,0x40,0x00}, /* i */
        {0x20,0x40,0x44,0x3D,0x00}, /* j */
        {0x7F,0x10,0x28,0x44,0x00}, /* k */
        {0x00,0x41,0x7F,0x40,0x00}, /* l */
        {0x7C,0x04,0x18,0x04,0x78}, /* m */
        {0x7C,0x08,0x04,0x04,0x78}, /* n */
        {0x38,0x44,0x44,0x44,0x38}, /* o */
        {0x7C,0x14,0x14,0x14,0x08}, /* p */
        {0x08,0x14,0x14,0x18,0x7C}, /* q */
        {0x7C,0x08,0x04,0x04,0x08}, /* r */
        {0x48,0x54,0x54,0x54,0x20}, /* s */
        {0x04,0x3F,0x44,0x40,0x20}, /* t */
        {0x3C,0x40,0x40,0x20,0x7C}, /* u */
        {0x1C,0x20,0x40,0x20,0x1C}, /* v */
        {0x3C,0x40,0x30,0x40,0x3C}, /* w */
        {0x44,0x28,0x10,0x28,0x44}, /* x */
        {0x0C,0x50,0x50,0x50,0x3C}, /* y */
        {0x44,0x64,0x54,0x4C,0x44}  /* z */
    };

    if (c >= 'a' && c <= 'z')
        return lowercase_font[c - 'a'];

    if (c >= 'A' && c <= 'Z')
        return font[c - 'A'];

    if (c >= '0' && c <= '9')
        return font[26 + c - '0'];

    switch (c) {
        case ':': return colon;
        case '-': return dash;
        case '.': return dot;
        case '/': return slash;
        case '@': return at_sign;
        case '_': return underscore;
        case '!': return exclamation;
        case '?': return question;
        case '#': return hash;
        case '+': return plus;
        case '=': return equal;
        case '<': return less;
        case '>': return greater;
        case '%': return percent;
        case '&': return ampersand;
        case '*': return asterisk;
        case '^': return caret;
        case '|': return pipe;
        case '{': return left_brace;
        case '}': return right_brace;
        case '(': return left_paren;
        case ')': return right_paren;
        case '~': return tilde;
        case '"': return quote;
        case ';': return semicolon;
        default: return blank;
    }
}

static void draw_char(int x, int y, char c,
                      uint32_t color, int scale)
{
    const uint8_t *data = glyph(c);

    for (int col = 0; col < 5; col++) {
        for (int row = 0; row < 7; row++) {
            if (data[col] & (1u << row)) {
                rectangle(x + col * scale,
                          y + row * scale,
                          scale, scale, color);
            }
        }
    }
}

static void draw_text(int x, int y, const char *s,
                      uint32_t color, int scale)
{
    while (*s) {
        draw_char(x, y, *s, color, scale);
        x += 6 * scale;
        s++;
    }
}

static void draw_text_limit(int x, int y, const char *s,
                            uint32_t color, int scale,
                            int max_chars)
{
    int count = 0;

    while (*s && count < max_chars) {
        draw_char(x, y, *s, color, scale);
        x += 6 * scale;
        s++;
        count++;
    }
}

static void draw_outline(int x, int y, int w, int h,
                         uint32_t color)
{
    rectangle(x, y, w, 1, color);
    rectangle(x, y + h - 1, w, 1, color);
    rectangle(x, y, 1, h, color);
    rectangle(x + w - 1, y, 1, h, color);
}

static void draw_line(int x1, int y1, int x2, int y2,
                      uint32_t color)
{
    int dx = x2 - x1;
    int dy = y2 - y1;

    int steps = dx;
    if (steps < 0) steps = -steps;

    int abs_dy = dy;
    if (abs_dy < 0) abs_dy = -abs_dy;

    if (abs_dy > steps)
        steps = abs_dy;

    if (steps == 0) {
        rectangle(x1, y1, 1, 1, color);
        return;
    }

    for (int i = 0; i <= steps; i++) {
        int x = x1 + (dx * i) / steps;
        int y = y1 + (dy * i) / steps;
        rectangle(x, y, 2, 2, color);
    }
}

static void number_to_text(uint64_t number, char *output)
{
    char reverse[24];
    uint32_t length = 0;

    if (number == 0) {
        output[0] = '0';
        output[1] = '\0';
        return;
    }

    while (number > 0 && length < sizeof(reverse)) {
        reverse[length++] = (char)('0' + number % 10);
        number /= 10;
    }

    for (uint32_t i = 0; i < length; i++)
        output[i] = reverse[length - 1 - i];

    output[length] = '\0';
}

static void format_uptime(uint64_t seconds, char *output)
{
    uint64_t hours = seconds / 3600;
    uint64_t minutes = (seconds / 60) % 60;
    uint64_t secs = seconds % 60;

    if (hours > 99)
        hours = 99;

    output[0] = (char)('0' + (hours / 10));
    output[1] = (char)('0' + (hours % 10));
    output[2] = ':';
    output[3] = (char)('0' + (minutes / 10));
    output[4] = (char)('0' + (minutes % 10));
    output[5] = ':';
    output[6] = (char)('0' + (secs / 10));
    output[7] = (char)('0' + (secs % 10));
    output[8] = '\0';
}

static void draw_background(int sw, int sh)
{
    rectangle(0, 0, sw, sh, BG);

    for (int y = 0; y < sh; y += 8) {
        uint32_t color = (y < sh / 2) ? BG_BLUE : BG;
        rectangle(0, y, sw, 4, color);
    }

    int cx = sw - 100;
    int cy = 170;

    for (int radius = 45; radius <= 85; radius += 20) {
        for (int angle = 0; angle < 360; angle += 4) {
            /*
             * Small circular accents, drawn using an integer
             * approximation to avoid floating-point operations.
             */
            int x = (radius * (360 - angle)) / 360;
            int y = (radius * angle) / 360;

            rectangle(cx + x - y / 2,
                      cy + y - x / 2,
                      2, 2, 0x123C60);
        }
    }

    rectangle(cx - 3, cy - 3, 7, 7, CYAN);

    draw_line(sw / 2, 80, sw / 2 + 80, 80, 0x173B59);
    draw_line(sw / 2 + 80, 80, sw / 2 + 80, 110, 0x173B59);
    draw_line(sw / 2 + 80, 110, sw - 20, 110, 0x173B59);

    for (int y = 90; y < sh - 55; y += 36) {
        for (int x = 20; x < sw; x += 48) {
            if (((x + y) / 12) % 3 == 0)
                rectangle(x, y, 2, 2, 0x1B3C59);
        }
    }

    rectangle(0, sh - 3, sw, 3, BLUE);
}

static void draw_card(int x, int y, int w, int h,
                      const char *heading,
                      const char *value,
                      uint32_t accent)
{
    rectangle(x, y, w, h, PANEL);
    draw_outline(x, y, w, h, BORDER);

    rectangle(x, y, 4, h, accent);
    rectangle(x + 15, y + 13, 7, 7, accent);

    draw_text(x + 31, y + 12, heading, MUTED, 1);
    draw_text_limit(x + 17, y + 42, value,
                    WHITE, 2, (w - 28) / 12);

    rectangle(x + 17, y + h - 12,
              w - 34, 2, 0x24415D);
}


static const char *gui_task_state(uint32_t state)
{
    switch (state) {
        case 1: return "READY";
        case 2: return "RUN";
        case 3: return "PAUSED";
        case 4: return "STOP";
        default: return "UNKNOWN";
    }
}

static void draw_monitor(int x, int y, int w, int h)
{
    scheduler_task_info_t task_list[8];
    scheduler_stats_t stats;

    uint32_t count = scheduler_get_snapshot(
        task_list, 8, &stats
    );

    char number[24];

    rectangle(x, y, w, h, PANEL);
    draw_outline(x, y, w, h, BORDER);
    rectangle(x, y, w, 3, BLUE);

    draw_text(x + 14, y + 13,
              "TASK MANAGER", CYAN, 2);

    rectangle(x + 12, y + 38, w - 24, 1, BORDER);

    draw_text(x + 14, y + 49, "ACTIVE TASKS", MUTED, 1);
    number_to_text(stats.total, number);
    draw_text(x + 14, y + 65, number, GREEN, 2);

    draw_text(x + 75, y + 49, "READY", MUTED, 1);
    number_to_text(stats.ready, number);
    draw_text(x + 75, y + 65, number, WHITE, 2);

    draw_text(x + 135, y + 49, "PAUSED", MUTED, 1);
    number_to_text(stats.paused, number);
    draw_text(x + 135, y + 65, number, ORANGE, 2);

    rectangle(x + 12, y + 94, w - 24, 1, BORDER);

    draw_text(x + 14, y + 105,
              "ID  TASK          STATE", MUTED, 1);

    int row_y = y + 124;
    int row_height = 23;
    int max_rows = (h - 230) / row_height;

    if (max_rows < 0)
        max_rows = 0;
    if (max_rows > 8)
        max_rows = 8;

    for (uint32_t i = 0; i < count && i < (uint32_t)max_rows; i++) {
        char id_text[12];

        number_to_text(task_list[i].id, id_text);

        draw_text_limit(x + 14, row_y,
                        id_text, CYAN, 1, 3);

        draw_text_limit(x + 39, row_y,
                        task_list[i].name, WHITE, 1, 11);

        const char *state = gui_task_state(task_list[i].state);

        uint32_t color = MUTED;

        if (task_list[i].state == 2)
            color = GREEN;
        else if (task_list[i].state == 3)
            color = ORANGE;

        draw_text_limit(x + w - 65, row_y,
                        state, color, 1, 9);

        row_y += row_height;
    }

    if (!count)
        draw_text(x + 14, row_y, "NO TASKS", MUTED, 1);

    int footer_y = y + h - 83;

    rectangle(x + 12, footer_y - 9, w - 24, 1, BORDER);

    draw_text(x + 14, footer_y,
              "CONTEXT SWITCHES", MUTED, 1);

    number_to_text(stats.context_switches, number);
    draw_text_limit(x + 14, footer_y + 15,
                    number, CYAN, 2, (w - 28) / 12);

    draw_text(x + 14, footer_y + 43,
              "PIT TICKS", MUTED, 1);

    number_to_text(stats.pit_ticks, number);
    draw_text_limit(x + 90, footer_y + 43,
                    number, WHITE, 1, (w - 100) / 6);
}

void gui_init(void)
{
    gui_console_clear();
    gui_draw();
}

void gui_set_system_info(const char *cpu,
                         uint64_t ram_mb,
                         uint64_t ticks,
                         uint64_t uptime_seconds)
{
    uint32_t i = 0;

    if (cpu) {
        while (cpu[i] && i < sizeof(cpu_name) - 1) {
            cpu_name[i] = cpu[i];
            i++;
        }
    }

    cpu_name[i] = '\0';

    system_ram_mb = ram_mb;
    system_ticks = ticks;
    system_uptime = uptime_seconds;
}

void gui_set_clock(const char *time_text, const char *date_text)
{
    if (time_text) {
        for (int i = 0; i < 8; i++)
            system_clock[i] = time_text[i];
        system_clock[8] = '\0';
    }

    if (date_text) {
        for (int i = 0; i < 8; i++)
            system_date[i] = date_text[i];
        system_date[8] = '\0';
    }
}

void gui_draw(void)
{
    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();

    if (sw < 500 || sh < 300)
        return;

    draw_background(sw, sh);

    /* Top navigation bar */
    rectangle(0, 0, sw, 62, PANEL);
    rectangle(0, 60, sw, 2, CYAN);

    draw_text(25, 19, "DEVIL OS", CYAN, 3);
    draw_text(190, 27, "SYSTEM DASHBOARD", MUTED, 1);

    draw_text(sw - 300, 25, "TIME", MUTED, 1);
    draw_text(sw - 260, 22, system_clock, CYAN, 1);

    draw_text(sw - 145, 25, "DATE", MUTED, 1);
    draw_text(sw - 105, 22, system_date, WHITE, 1);

    /* Welcome area */
    draw_text(32, 91, "WELCOME TO DEVIL OS", WHITE, 3);
    draw_text(34, 130,
              "YOUR SYSTEM YOUR CONTROL", MUTED, 1);

    rectangle(32, 157, 120, 3, CYAN);
    rectangle(152, 157, 40, 3, BLUE);

    /* Dashboard cards */
    int gap = 14;
    int card_y = 180;
    int card_h = 88;
    int card_w = (sw - 64 - 2 * gap) / 3;

    draw_card(32, card_y, card_w, card_h,
              "SYSTEM", "ONLINE", CYAN);

    draw_card(32 + card_w + gap, card_y,
              card_w, card_h,
              "CPU", "DETECTED", BLUE);

    char ram_value[24];
    number_to_text(system_ram_mb, ram_value);

    draw_card(32 + 2 * (card_w + gap), card_y,
              card_w, card_h,
              "RAM MB", ram_value, GREEN);

    /* Main content panels */
    int panel_y = 290;
    int bottom = sh - 50;
    int panel_h = bottom - panel_y;

    if (panel_h >= 100) {
        int content_w = sw - 64;
        int monitor_w = content_w / 3;
        int panel_gap = 14;
        int terminal_w = content_w - monitor_w - panel_gap;

        /* Terminal */
        rectangle(32, panel_y, terminal_w, panel_h, PANEL);
        draw_outline(32, panel_y, terminal_w,
                     panel_h, BORDER);

        rectangle(32, panel_y, terminal_w, 3, CYAN);

        draw_text(50, panel_y + 15,
                  "DEVIL OS TERMINAL", CYAN, 2);

        rectangle(48, panel_y + 40,
                  terminal_w - 32, 1, BORDER);

        int visible = (panel_h - 83) / 18;

        if (visible > CONSOLE_ROWS)
            visible = CONSOLE_ROWS;

        if (visible < 0)
            visible = 0;

        int first = (int)console_line_count - visible
                    - (int)console_scroll_offset;

        if (first < 0)
            first = 0;

        for (int i = 0; i < visible; i++) {
            int row = first + i;

            if (row >= 0 && row < (int)console_line_count &&
                console_lines[row][0] != '\0') {
                draw_text_limit(51,
                                panel_y + 51 + i * 18,
                                console_lines[row],
                                WHITE, 1,
                                (terminal_w - 40) / 6);
            }
        }

        int input_y = panel_y + panel_h - 27;

        rectangle(48, input_y - 8,
                  terminal_w - 32, 1, BORDER);

        draw_text(51, input_y, "DEVIL>", GREEN, 1);
        draw_text_limit(105, input_y,
                        console_input, WHITE, 1,
                        (terminal_w - 80) / 6);

        /* System monitor */
        draw_monitor(32 + terminal_w + panel_gap,
                     panel_y, monitor_w, panel_h);
    }

    /* Bottom taskbar */
    rectangle(0, sh - 38, sw, 38, PANEL);
    rectangle(0, sh - 38, sw, 1, CYAN);

    rectangle(18, sh - 25, 8, 8, CYAN);
    draw_text(36, sh - 24,
              "DEVIL OS ALPHA 3.1", MUTED, 1);

    draw_text(sw - 155, sh - 24,
              system_ticks ? "TIMER ACTIVE" : "TIMER WAIT",
              system_ticks ? GREEN : ORANGE, 1);
}

/*
 * Update only the clock area. Do not repaint the whole screen.
 */
void gui_update_clock(void)
{
    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();

    if (sw < 500 || sh < 300)
        return;

    rectangle(sw - 310, 0, 310, 60, PANEL);

    draw_text(sw - 300, 25, "TIME", MUTED, 1);
    draw_text(sw - 260, 22, system_clock, CYAN, 1);

    draw_text(sw - 145, 25, "DATE", MUTED, 1);
    draw_text(sw - 105, 22, system_date, WHITE, 1);
}

/*
 * Update only the RAM card and system monitor.
 * The background, terminal and dashboard remain untouched.
 */
void gui_update_dynamic(void)
{
    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();

    if (sw < 500 || sh < 300)
        return;

    int gap = 14;
    int card_y = 180;
    int card_h = 88;
    int card_w = (sw - 64 - 2 * gap) / 3;

    char ram_value[24];
    number_to_text(system_ram_mb, ram_value);

    draw_card(32 + 2 * (card_w + gap), card_y,
              card_w, card_h,
              "RAM MB", ram_value, GREEN);

    int panel_y = 290;
    int bottom = sh - 50;
    int panel_h = bottom - panel_y;

    if (panel_h >= 100) {
        int content_w = sw - 64;
        int monitor_w = content_w / 3;
        int panel_gap = 14;
        int terminal_w = content_w - monitor_w - panel_gap;

        draw_monitor(32 + terminal_w + panel_gap,
                     panel_y, monitor_w, panel_h);
    }
}

void gui_console_clear(void)
{
    for (int row = 0; row < CONSOLE_ROWS; row++) {
        for (int col = 0; col < CONSOLE_COLS; col++)
            console_lines[row][col] = '\0';
    }

    for (int i = 0; i < 64; i++)
        console_input[i] = '\0';

    console_line_count = 0;
    console_scroll_offset = 0;
}

void gui_console_add_line(const char *line)
{
    if (!line)
        return;

    if (console_line_count >= CONSOLE_ROWS) {
        for (int row = 0; row < CONSOLE_ROWS - 1; row++) {
            for (int col = 0; col < CONSOLE_COLS; col++)
                console_lines[row][col] =
                    console_lines[row + 1][col];
        }

        console_line_count = CONSOLE_ROWS - 1;
    }

    int row = (int)console_line_count;
    int i = 0;

    while (line[i] && i < CONSOLE_COLS - 1) {
        console_lines[row][i] = line[i];
        i++;
    }

    console_lines[row][i] = '\0';
    console_line_count++;
    console_scroll_offset = 0;
}

void gui_console_set_input(const char *input)
{
    int i = 0;

    if (!input) {
        console_input[0] = '\0';
        return;
    }

    while (input[i] && i < 63) {
        console_input[i] = input[i];
        i++;
    }

    console_input[i] = '\0';
}

void gui_console_scroll(int lines)
{
    int sh = (int)framebuffer_height();
    int panel_h = sh - 50 - 290;
    int visible = panel_h >= 100 ? (panel_h - 83) / 18 : 0;

    if (visible > CONSOLE_ROWS)
        visible = CONSOLE_ROWS;

    int maximum = (int)console_line_count - visible;

    if (maximum < 0)
        maximum = 0;

    if (lines > 0) {
        console_scroll_offset += (uint32_t)lines;

        if (console_scroll_offset > (uint32_t)maximum)
            console_scroll_offset = (uint32_t)maximum;
    } else if (lines < 0) {
        uint32_t amount = (uint32_t)(-lines);

        if (amount > console_scroll_offset)
            console_scroll_offset = 0;
        else
            console_scroll_offset -= amount;
    }
}
