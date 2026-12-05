#include <stdint.h>

#include "gui.h"
#include "framebuffer.h"
#include "scheduler.h"
#include "packages.h"
#include "dv_calc.h"
#include "dv_ted.h"
#include "vfs.h"
#include "keyboard.h"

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

/* GUI_ALPHA_32_WINDOW_MANAGER */
#define GUI_APP_COUNT 7
#define GUI_TITLE_HEIGHT 30
#define GUI_TASKBAR_HEIGHT 38

typedef struct {
    int open;
    int minimized;
    int maximized;
    int x, y, w, h;
    int old_x, old_y, old_w, old_h;
} gui_window_t;

static gui_window_t gui_windows[GUI_APP_COUNT];

static const char *gui_app_names[GUI_APP_COUNT] = {
    "TERMINAL",
    "TASK MANAGER",
    "FILE MANAGER",
    "SETTINGS",
    "APPLICATION MANAGER",
    "CALCULATOR",
    "TEXT EDITOR"
};

static int gui_active_app = -1;
static int gui_mouse_x = 400;
static int gui_mouse_y = 300;
static uint8_t gui_mouse_buttons = 0;
static uint8_t gui_old_buttons = 0;

static int gui_dragging = 0;
static int gui_drag_x = 0;
static int gui_drag_y = 0;
static int gui_redraw_needed = 0;


/* DEVIL OS ALPHA 3.4 - Application Manager state */
#define GUI_APP_SEARCH_SIZE 32
#define GUI_PACKAGE_MAX 8

static char gui_app_search[GUI_APP_SEARCH_SIZE];
static int gui_app_search_focus = 0;
static int gui_app_visible_indices[GUI_PACKAGE_MAX];
static int gui_app_visible_count = 0;
static char gui_app_manager_message[64] =
    "DISK APPLICATION REGISTRY";

static char gui_app_lower(char c)
{
    if (c >= 'A' && c <= 'Z')
        return (char)(c - 'A' + 'a');
    return c;
}

static int gui_app_contains(const char *text, const char *query)
{
    if (!query[0])
        return 1;

    for (int i = 0; text[i]; i++) {
        int j = 0;

        while (query[j] &&
               text[i + j] &&
               gui_app_lower(text[i + j]) ==
                   gui_app_lower(query[j])) {
            j++;
        }

        if (!query[j])
            return 1;
    }

    return 0;
}

static void gui_app_manager_refresh(void)
{
    gui_app_visible_count = 0;

    uint32_t count = packages_app_count();

    for (uint32_t i = 0;
         i < count && i < GUI_PACKAGE_MAX;
         i++) {

        packages_app_info_t info;

        if (!packages_app_get(i, &info))
            continue;

        if (!gui_app_contains(info.name, gui_app_search) &&
            !gui_app_contains(info.description, gui_app_search))
            continue;

        gui_app_visible_indices[gui_app_visible_count++] =
            (int)i;
    }
}



#define GUI_CURSOR_WIDTH 16
#define GUI_CURSOR_HEIGHT 20

static uint32_t gui_cursor_saved[20][16];
static int gui_cursor_saved_x;
static int gui_cursor_saved_y;
static int gui_cursor_saved_w;
static int gui_cursor_saved_h;
static int gui_cursor_visible = 0;

static uint32_t gui_drag_background[420][660];
static int gui_drag_bg_x;
static int gui_drag_bg_y;
static int gui_drag_bg_w;
static int gui_drag_bg_h;
static int gui_drag_bg_valid = 0;


static void gui_restore_mouse(void);




/* Alpha 3.6 built-in applications. */
static dvcalc gui_calculator;
static int gui_calculator_ready = 0;

static dvted gui_editor;
static char gui_editor_storage[256];
static char gui_editor_path[64] = "/notes.txt";
static int gui_editor_path_focus = 0;
static int gui_editor_ready = 0;

static void gui_editor_initialize(void)
{
    if (gui_editor_ready)
        return;

    dvted_init(
        &gui_editor,
        gui_editor_storage,
        sizeof(gui_editor_storage)
    );

    gui_editor_ready = 1;
}

static void gui_open_app(int app);

static void gui_draw_windows(void);
static void gui_draw_launchers(void);
static void gui_draw_mouse(void);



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

    for (int i = 0; i < GUI_APP_COUNT; i++) {
        gui_windows[i].open = 0;
        gui_windows[i].minimized = 0;
        gui_windows[i].maximized = 0;
    }

    dvcalc_init(&gui_calculator);
    gui_calculator_ready = 1;
    gui_editor_initialize();
    gui_open_app(0);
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

    framebuffer_frame_begin();
    gui_restore_mouse();
    gui_drag_bg_valid = 0;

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

    gui_draw_launchers();

    /* Dashboard cards */
    int gap = 14;
    int card_y = 202;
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
    int panel_y = 310;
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
        /* Task Manager is now a separate application window. */
    }

    /* Bottom taskbar background must be behind its buttons. */
    rectangle(0, sh - 38, sw, 38, PANEL);
    rectangle(0, sh - 38, sw, 1, CYAN);

    rectangle(18, sh - 25, 8, 8, CYAN);
    draw_text(36, sh - 24,
              "DEVIL OS ALPHA 3.4", MUTED, 1);

    draw_text(sw - 155, sh - 24,
              system_ticks ? "TIMER ACTIVE" : "TIMER WAIT",
              system_ticks ? GREEN : ORANGE, 1);

    /* Windows and their taskbar buttons are drawn on top. */
    gui_draw_windows();
    gui_draw_mouse();
    framebuffer_frame_end();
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

    framebuffer_frame_begin();
    gui_restore_mouse();

    rectangle(sw - 310, 0, 310, 60, PANEL);

    draw_text(sw - 300, 25, "TIME", MUTED, 1);
    draw_text(sw - 260, 22, system_clock, CYAN, 1);

    draw_text(sw - 145, 25, "DATE", MUTED, 1);
    draw_text(sw - 105, 22, system_date, WHITE, 1);

    gui_draw_mouse();
    framebuffer_frame_end();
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

    framebuffer_frame_begin();
    gui_restore_mouse();

    int gap = 14;
    int card_w = (sw - 64 - 2 * gap) / 3;

    char ram_value[24];
    number_to_text(system_ram_mb, ram_value);

    /*
     * Update the RAM card only when no visible application window
     * covers it. Never redraw all windows during a dynamic update:
     * doing so can overwrite the drag-background snapshot and cause
     * window trails, blinking, and repeated-looking window images.
     */
    int card_x = 32 + 2 * (card_w + gap);
    int card_y = 202;
    int card_h = 88;
    int card_covered = 0;

    for (int i = 0; i < GUI_APP_COUNT; i++) {
        gui_window_t *w = &gui_windows[i];

        if (!w->open || w->minimized)
            continue;

        int intersects =
            w->x < card_x + card_w &&
            w->x + w->w + 5 > card_x &&
            w->y < card_y + card_h &&
            w->y + w->h + 5 > card_y;

        if (intersects) {
            card_covered = 1;
            break;
        }
    }

    if (!card_covered) {
        draw_card(
            card_x,
            card_y,
            card_w,
            card_h,
            "RAM MB",
            ram_value,
            GREEN
        );
    }

    /* Refresh only the timer status at the right of the taskbar. */
    rectangle(sw - 165, sh - 32, 165, 32, PANEL);

    draw_text(
        sw - 155,
        sh - 24,
        system_ticks ? "TIMER ACTIVE" : "TIMER WAIT",
        system_ticks ? GREEN : ORANGE,
        1
    );

    gui_draw_mouse();
    framebuffer_frame_end();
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


/* ============================================================
   DEVIL OS ALPHA 3.2 WINDOW MANAGER
   ============================================================ */



static int gui_min(int a, int b)
{
    return a < b ? a : b;
}

static int gui_max(int a, int b)
{
    return a > b ? a : b;
}

static void gui_raise_app(int app)
{
    if (app < 0 || app >= GUI_APP_COUNT)
        return;

    gui_active_app = app;
}

static void gui_open_app(int app)
{
    if (app < 0 || app >= GUI_APP_COUNT)
        return;

    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();

    gui_window_t *w = &gui_windows[app];

    if (!w->open) {
        w->open = 1;
        w->minimized = 0;
        w->maximized = 0;

        w->w = gui_min(650, sw - 80);
        w->h = gui_min(410, sh - 110);

        if (w->w < 350) w->w = sw - 20;
        if (w->h < 220) w->h = sh - 55;

        w->x = (sw - w->w) / 2 + app * 12;
        w->y = (sh - w->h) / 2 + app * 10;

        if (w->x + w->w > sw - 10)
            w->x = sw - w->w - 10;

        if (w->y + w->h > sh - GUI_TASKBAR_HEIGHT - 5)
            w->y = sh - GUI_TASKBAR_HEIGHT - w->h - 5;

        w->old_x = w->x;
        w->old_y = w->y;
        w->old_w = w->w;
        w->old_h = w->h;
    }

    w->minimized = 0;
    gui_raise_app(app);
}

static void gui_draw_launchers(void)
{
    static const char *labels[GUI_APP_COUNT] = {
        "TERMINAL", "TASKS", "FILES", "SETTINGS", "APPS", "CALC", "EDITOR"
    };

    for (int i = 0; i < GUI_APP_COUNT; i++) {
        int x = 32 + i * 102;
        int y = 166;

        rectangle(x, y, 94, 24, PANEL);
        draw_outline(x, y, 94, 24, BORDER);
        rectangle(x + 5, y + 5, 4, 14, CYAN);
        draw_text_limit(x + 14, y + 9,
                        labels[i], WHITE, 1, 13);
    }
}

static void gui_draw_terminal_window(gui_window_t *w)
{
    int x = w->x + 14;
    int y = w->y + 44;
    int width = w->w - 28;
    int height = w->h - 58;

    rectangle(x, y, width, height, BG);
    draw_outline(x, y, width, height, BORDER);

    int visible = (height - 42) / 18;
    if (visible > CONSOLE_ROWS) visible = CONSOLE_ROWS;
    if (visible < 0) visible = 0;

    int first = (int)console_line_count - visible
                - (int)console_scroll_offset;

    if (first < 0) first = 0;

    for (int i = 0; i < visible; i++) {
        int row = first + i;

        if (row >= 0 && row < (int)console_line_count &&
            console_lines[row][0]) {
            draw_text_limit(x + 10, y + 10 + i * 18,
                            console_lines[row], WHITE, 1,
                            (width - 20) / 6);
        }
    }

    draw_text(x + 10, y + height - 22, "DEVIL>", GREEN, 1);
    draw_text_limit(x + 64, y + height - 22,
                    console_input, WHITE, 1,
                    (width - 78) / 6);
}

static void gui_draw_task_window(gui_window_t *w)
{
    draw_monitor(w->x + 10, w->y + 40,
                 w->w - 20, w->h - 50);
}

static void gui_draw_file_window(gui_window_t *w)
{
    int x = w->x + 22;
    int y = w->y + 55;

    draw_text(x, y, "DEVIL OS FILE MANAGER", CYAN, 2);
    draw_text(x, y + 36, "VIRTUAL FILE SYSTEM", MUTED, 1);
    draw_text(x, y + 62, "Use the terminal commands:", WHITE, 1);
    draw_text(x, y + 84, "TREE   LS   PWD   CD", GREEN, 1);
    draw_text(x, y + 106, "MKDIR  TOUCH  CAT", GREEN, 1);
    draw_text(x, y + 128, "WRITE  RM", GREEN, 1);
    draw_text(x, y + 166, "DISK STORAGE: ATA", CYAN, 1);
}

static void gui_draw_settings_window(gui_window_t *w)
{
    int x = w->x + 22;
    int y = w->y + 55;

    draw_text(x, y, "SYSTEM SETTINGS", CYAN, 2);
    draw_text(x, y + 38, "DEVIL OS ALPHA 3.4", WHITE, 1);
    draw_text(x, y + 65, "CPU INFORMATION", MUTED, 1);
    draw_text_limit(x, y + 83, cpu_name, WHITE, 1,
                    (w->w - 50) / 6);
    draw_text(x, y + 115, "MEMORY MB", MUTED, 1);

    char ram[24];
    number_to_text(system_ram_mb, ram);
    draw_text(x, y + 133, ram, GREEN, 2);

    draw_text(x, y + 175, "SYSTEM UPTIME", MUTED, 1);
    char uptime[16];
    format_uptime(system_uptime, uptime);
    draw_text(x, y + 193, uptime, CYAN, 2);
}


/* Save the pixels underneath a window, including its shadow. */
static void gui_capture_drag_background(int app)
{
    if (app < 0 || app >= GUI_APP_COUNT)
        return;

    gui_window_t *w = &gui_windows[app];

    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();

    int width = w->w + 5;
    int height = w->h + 5;

    if (width > 660 || height > 420 ||
        width <= 0 || height <= 0)
    {
        gui_drag_bg_valid = 0;
        return;
    }

    if (w->x < 0 || w->y < 0 || w->x >= sw || w->y >= sh)
    {
        gui_drag_bg_valid = 0;
        return;
    }

    /* The 5-pixel shadow may extend past the screen edge. */
    if (w->x + width > sw)
        width = sw - w->x;

    if (w->y + height > sh)
        height = sh - w->y;

    gui_drag_bg_x = w->x;
    gui_drag_bg_y = w->y;
    gui_drag_bg_w = width;
    gui_drag_bg_h = height;

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            gui_drag_background[y][x] =
                framebuffer_read_pixel(w->x + x, w->y + y);
        }
    }

    gui_drag_bg_valid = 1;
}

/* Restore the exact pixels previously covered by the moving window. */
static void gui_restore_drag_background(void)
{
    if (!gui_drag_bg_valid)
        return;

    for (int y = 0; y < gui_drag_bg_h; y++) {
        for (int x = 0; x < gui_drag_bg_w; x++) {
            framebuffer_write_pixel(
                gui_drag_bg_x + x,
                gui_drag_bg_y + y,
                gui_drag_background[y][x]
            );
        }
    }

    gui_drag_bg_valid = 0;
}


static void gui_draw_app_manager_window(gui_window_t *w)
{
    int x = w->x + 18;
    int y = w->y + 48;

    gui_app_manager_refresh();

    draw_text(x, y, "APPLICATION CATALOGUE", CYAN, 2);
    draw_text(x, y + 27,
              "SEARCH AND MANAGE DISK APPLICATION RECORDS",
              MUTED, 1);

    /* Search field */
    int search_y = w->y + 82;

    rectangle(x, search_y, w->w - 36, 26, BG_BLUE);
    draw_outline(x, search_y, w->w - 36, 26,
                 gui_app_search_focus ? CYAN : BORDER);

    if (gui_app_search[0]) {
        draw_text_limit(x + 9, search_y + 9,
                        gui_app_search, WHITE, 1, 30);
    } else {
        draw_text(x + 9, search_y + 9,
                  "TYPE TO SEARCH APPLICATIONS",
                  MUTED, 1);
    }

    /* Catalogue rows */
    for (int row = 0; row < gui_app_visible_count; row++) {
        int index = gui_app_visible_indices[row];

        packages_app_info_t info;

        if (!packages_app_get((uint32_t)index, &info))
            continue;

        int row_y = w->y + 119 + row * 38;
        int row_x = w->x + 16;
        int row_w = w->w - 32;

        rectangle(row_x, row_y, row_w, 34, PANEL_LIGHT);
        draw_outline(row_x, row_y, row_w, 34, BORDER);

        draw_text_limit(row_x + 9, row_y + 13,
                        info.name, WHITE, 1, 17);

        draw_text_limit(row_x + 125, row_y + 13,
                        info.version, CYAN, 1, 8);

        draw_text_limit(row_x + 180, row_y + 13,
                        info.description, MUTED, 1, 24);

        draw_text_limit(
            w->x + w->w - 168,
            row_y + 13,
            info.installed ? "INSTALLED" : "AVAILABLE",
            info.installed ? GREEN : ORANGE,
            1, 10
        );

        int button_x = w->x + w->w - 94;

        rectangle(button_x, row_y + 5, 78, 24,
                  info.installed ? BG_BLUE : PANEL);

        draw_outline(button_x, row_y + 5, 78, 24,
                     info.installed ? ORANGE : CYAN);

        draw_text(
            button_x + (info.installed ? 16 : 10),
            row_y + 13,
            info.installed ? "REMOVE" : "INSTALL",
            WHITE, 1
        );
    }

    if (gui_app_visible_count == 0) {
        draw_text(x + 8, w->y + 145,
                  "NO MATCHING APPLICATIONS",
                  ORANGE, 1);
    }

    int footer_y = w->y + w->h - 29;

    rectangle(w->x + 16, footer_y - 9,
              w->w - 32, 1, BORDER);

    draw_text_limit(x, footer_y,
                    gui_app_manager_message,
                    CYAN, 1, 72);
}



static void gui_draw_calculator_window(gui_window_t *w)
{
    int x = w->x + 20;
    int y = w->y + 45;

    draw_text(x, y, "DEVIL CALCULATOR", CYAN, 2);

    rectangle(x, y + 34, w->w - 40, 43, BG);
    draw_outline(x, y + 34, w->w - 40, 43, BORDER);

    draw_text_limit(
        x + 10, y + 49,
        dvcalc_display(&gui_calculator),
        WHITE, 2, (w->w - 65) / 12
    );

    static const char keys[16] = {
        '7','8','9','/',
        '4','5','6','*',
        '1','2','3','-',
        'c','0','=','+'
    };

    int gap = 6;
    int start_x = x;
    int start_y = y + 88;
    int button_w = (w->w - 40 - 3 * gap) / 4;
    int button_h = 43;

    for (int i = 0; i < 16; i++) {
        int col = i % 4;
        int row = i / 4;
        int bx = start_x + col * (button_w + gap);
        int by = start_y + row * (button_h + gap);

        rectangle(bx, by, button_w, button_h, PANEL_LIGHT);
        draw_outline(bx, by, button_w, button_h, BORDER);

        char label[2] = { keys[i], '\0' };

        draw_text(
            bx + button_w / 2 - 3,
            by + 16,
            label,
            CYAN,
            1
        );
    }

    draw_text(
        x, start_y + 4 * (button_h + gap) + 5,
        "KEYBOARD: 0-9  .  +  -  *  /  ENTER  BACKSPACE",
        MUTED, 1
    );
}

static void gui_draw_editor_window(gui_window_t *w)
{
    gui_editor_initialize();

    int x = w->x + 16;
    int y = w->y + 43;

    draw_text(x, y, "DEVIL TEXT EDITOR", CYAN, 2);

    int path_y = y + 32;
    int path_w = w->w - 180;

    rectangle(x, path_y, path_w, 27, BG_BLUE);
    draw_outline(
        x, path_y, path_w, 27,
        gui_editor_path_focus ? CYAN : BORDER
    );

    draw_text_limit(
        x + 7, path_y + 9,
        gui_editor_path, WHITE, 1,
        (path_w - 12) / 6
    );

    int button_x = x + path_w + 8;

    rectangle(button_x, path_y, 58, 27, PANEL_LIGHT);
    draw_outline(button_x, path_y, 58, 27, CYAN);
    draw_text(button_x + 12, path_y + 9, "LOAD", WHITE, 1);

    rectangle(button_x + 64, path_y, 58, 27, PANEL_LIGHT);
    draw_outline(button_x + 64, path_y, 58, 27, GREEN);
    draw_text(button_x + 74, path_y + 9, "SAVE", WHITE, 1);

    int body_y = path_y + 38;
    int body_h = w->h - (body_y - w->y) - 28;

    rectangle(x, body_y, w->w - 32, body_h, BG);
    draw_outline(x, body_y, w->w - 32, body_h, BORDER);

    size_t rows = (size_t)((body_h - 18) / 17);
    if (rows == 0)
        rows = 1;

    size_t top = dvted_scroll_for_cursor(
        &gui_editor, 0, rows
    );

    size_t line_count = dvted_line_count(&gui_editor);
    size_t cursor_line = 0;
    size_t cursor_col = 0;

    dvted_line_col(
        &gui_editor, &cursor_line, &cursor_col
    );

    for (size_t row = 0; row < rows; row++) {
        size_t line_number = top + row;

        if (line_number >= line_count)
            break;

        size_t offset = dvted_line_offset(
            &gui_editor, line_number
        );

        if (offset == (size_t)-1)
            continue;

        char line[96];
        size_t n = 0;

        while (n < sizeof(line) - 1) {
            char ch = dvted_at(&gui_editor, offset + n);

            if (ch == '\0' || ch == '\n')
                break;

            line[n++] = ch;
        }

        line[n] = '\0';

        draw_text_limit(
            x + 9,
            body_y + 10 + (int)row * 17,
            line,
            WHITE,
            1,
            (w->w - 58) / 6
        );

        if (line_number == cursor_line) {
            int cursor_x = x + 9 + (int)cursor_col * 6;
            int cursor_y = body_y + 10 + (int)row * 17;

            draw_text(cursor_x, cursor_y, "_", CYAN, 1);
        }
    }

    draw_text(
        x + 8,
        w->y + w->h - 17,
        gui_editor_path_focus
            ? "TYPE FILE PATH, PRESS ENTER, THEN EDIT"
            : "EDITOR ACTIVE - ARROWS MOVE - BACKSPACE DELETE",
        MUTED,
        1
    );
}

static void gui_draw_one_window(int app)
{
    gui_window_t *w = &gui_windows[app];

    if (!w->open || w->minimized)
        return;

    if (app == gui_active_app)
        gui_capture_drag_background(app);

    int x = w->x;
    int y = w->y;
    int width = w->w;
    int height = w->h;

    rectangle(x + 5, y + 5, width, height, 0x030914);
    rectangle(x, y, width, height, PANEL);
    draw_outline(x, y, width, height, CYAN);

    rectangle(x + 1, y + 1, width - 2,
              GUI_TITLE_HEIGHT, PANEL_LIGHT);

    draw_text_limit(x + 12, y + 11,
                    gui_app_names[app], WHITE, 1,
                    (width - 100) / 6);

    /* Minimize control */
    rectangle(x + width - 66, y + 7, 18, 16, BLUE);
    rectangle(x + width - 62, y + 18, 10, 2, WHITE);

    /* Maximize control */
    rectangle(x + width - 43, y + 7, 18, 16, GREEN);
    draw_outline(x + width - 39, y + 10, 10, 9, WHITE);

    /* Close control */
    rectangle(x + width - 20, y + 7, 14, 16, ORANGE);
    draw_line(x + width - 17, y + 10,
              x + width - 9, y + 20, WHITE);
    draw_line(x + width - 9, y + 10,
              x + width - 17, y + 20, WHITE);

    if (app == 0)
        gui_draw_terminal_window(w);
    else if (app == 1)
        gui_draw_task_window(w);
    else if (app == 2)
        gui_draw_file_window(w);
    else if (app == 3)
        gui_draw_settings_window(w);
    else if (app == 4)
        gui_draw_app_manager_window(w);
    else if (app == 5)
        gui_draw_calculator_window(w);
    else
        gui_draw_editor_window(w);
}

static void gui_draw_windows(void)
{
    /* Draw inactive windows first and the active window last. */
    for (int i = 0; i < GUI_APP_COUNT; i++) {
        if (i != gui_active_app)
            gui_draw_one_window(i);
    }

    if (gui_active_app >= 0)
        gui_draw_one_window(gui_active_app);

    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();

    /* Running application buttons. */
    int button_x = 220;

    for (int i = 0; i < GUI_APP_COUNT; i++) {
        if (!gui_windows[i].open)
            continue;

        rectangle(button_x, sh - 32, 78, 23,
                  i == gui_active_app ? BG_BLUE : PANEL_LIGHT);

        draw_outline(button_x, sh - 32, 78, 23,
                     i == gui_active_app ? CYAN : BORDER);

        draw_text_limit(button_x + 6, sh - 24,
                        gui_app_names[i], WHITE, 1, 14);

        button_x += 82;
    }
}

static void gui_restore_mouse(void)
{
    if (!gui_cursor_visible)
        return;

    for (int y = 0; y < gui_cursor_saved_h; y++) {
        for (int x = 0; x < gui_cursor_saved_w; x++) {
            framebuffer_write_pixel(
                gui_cursor_saved_x + x,
                gui_cursor_saved_y + y,
                gui_cursor_saved[y][x]
            );
        }
    }

    gui_cursor_visible = 0;
}

static void gui_draw_mouse(void)
{
    static const char shape[GUI_CURSOR_HEIGHT][17] = {
        "#...............",
        "##..............",
        "#W#.............",
        "#WW#............",
        "#WWW#...........",
        "#WWWW#..........",
        "#WWWWW#.........",
        "#WWWWWW#........",
        "#WWWWWWW#.......",
        "#WWWWWWWW#......",
        "#WWWW#####......",
        "#WW#............",
        "#W#W#...........",
        "##.W#...........",
        "...#W#..........",
        "...#W#..........",
        "....#W#.........",
        "....###.........",
        "................",
        "................"
    };

    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();
    int x = gui_mouse_x;
    int y = gui_mouse_y;

    if (x < 0 || y < 0 || x >= sw || y >= sh)
        return;

    int width = sw - x;
    int height = sh - y;

    if (width > GUI_CURSOR_WIDTH)
        width = GUI_CURSOR_WIDTH;

    if (height > GUI_CURSOR_HEIGHT)
        height = GUI_CURSOR_HEIGHT;

    gui_cursor_saved_x = x;
    gui_cursor_saved_y = y;
    gui_cursor_saved_w = width;
    gui_cursor_saved_h = height;

    /* Save the exact framebuffer pixels under the cursor. */
    for (int row = 0; row < height; row++) {
        for (int col = 0; col < width; col++) {
            gui_cursor_saved[row][col] =
                framebuffer_read_pixel(x + col, y + row);
        }
    }

    gui_cursor_visible = 1;

    /* Draw a standard black-outlined white arrow. */
    for (int row = 0; row < height; row++) {
        for (int col = 0; col < width; col++) {
            char pixel = shape[row][col];

            if (pixel == '#') {
                framebuffer_draw_rect(
                    x + col, y + row, 1, 1, 0x02060B);
            } else if (pixel == 'W') {
                framebuffer_draw_rect(
                    x + col, y + row, 1, 1, 0xFFFFFF);
            }
        }
    }
}

static void gui_close_app(int app)
{
    if (app < 0 || app >= GUI_APP_COUNT)
        return;

    gui_windows[app].open = 0;
    gui_windows[app].minimized = 0;

    if (gui_active_app == app) {
        gui_active_app = -1;

        for (int i = GUI_APP_COUNT - 1; i >= 0; i--) {
            if (gui_windows[i].open &&
                !gui_windows[i].minimized) {
                gui_active_app = i;
                break;
            }
        }
    }
}

static int gui_point_in_window(int x, int y)
{
    for (int i = 0; i < GUI_APP_COUNT; i++) {
        gui_window_t *w = &gui_windows[i];

        if (w->open && !w->minimized &&
            x >= w->x && y >= w->y &&
            x < w->x + w->w && y < w->y + w->h)
            return 1;
    }

    return 0;
}


/*
 * Freestanding-safe string copy.
 * Volatile prevents compiler recognition as a library copy operation.
 */
static void gui_copy_message(char *destination,
                             const char *source)
{
    volatile char *out = (volatile char *)destination;

    while (*source)
        *out++ = *source++;

    *out = '\0';
}

static void gui_handle_click(int x, int y)
{
    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();

    /* Desktop launch buttons. */
    if (y >= 166 && y <= 190 && !gui_point_in_window(x, y)) {
        for (int i = 0; i < GUI_APP_COUNT; i++) {
            int left = 32 + i * 102;
            if (x >= left && x < left + 94) {
                gui_open_app(i);
                gui_redraw_needed = 1;
                return;
            }
        }
    }

    /* Taskbar application buttons. */
    if (y >= sh - GUI_TASKBAR_HEIGHT) {
        int bx = 220;

        for (int i = 0; i < GUI_APP_COUNT; i++) {
            if (!gui_windows[i].open)
                continue;

            if (x >= bx && x < bx + 78) {
                if (gui_active_app == i &&
                    !gui_windows[i].minimized) {
                    gui_windows[i].minimized = 1;
                    gui_active_app = -1;
                } else {
                    gui_windows[i].minimized = 0;
                    gui_raise_app(i);
                }
                gui_redraw_needed = 1;
                return;
            }

            bx += 82;
        }
        return;
    }

    /* Find the topmost visible window. */
    int app = gui_active_app;

    if (app < 0 || !gui_windows[app].open ||
        gui_windows[app].minimized ||
        x < gui_windows[app].x ||
        y < gui_windows[app].y ||
        x >= gui_windows[app].x + gui_windows[app].w ||
        y >= gui_windows[app].y + gui_windows[app].h) {
        app = -1;

        for (int i = GUI_APP_COUNT - 1; i >= 0; i--) {
            gui_window_t *w = &gui_windows[i];

            if (w->open && !w->minimized &&
                x >= w->x && y >= w->y &&
                x < w->x + w->w &&
                y < w->y + w->h) {
                app = i;
                break;
            }
        }
    }

    if (app < 0)
        return;

    if (app != gui_active_app)
        gui_redraw_needed = 1;

    gui_raise_app(app);

    gui_window_t *w = &gui_windows[app];
    int right = w->x + w->w;

    /* Calculator keypad mouse input. */
    if (app == 5 && y >= w->y + 133 &&
        y < w->y + 133 + 4 * 49) {

        int bx = w->x + 20;
        int by = w->y + 133;
        int bw = (w->w - 40 - 18) / 4;
        int col = (x - bx) / (bw + 6);
        int row = (y - by) / 49;

        if (col >= 0 && col < 4 &&
            row >= 0 && row < 4 &&
            x >= bx && x < bx + 4 * (bw + 6)) {

            static const char keys[16] = {
                '7','8','9','/',
                '4','5','6','*',
                '1','2','3','-',
                'c','0','=','+'
            };

            int index = row * 4 + col;
            dvcalc_key(&gui_calculator, keys[index]);
            gui_redraw_needed = 1;
            return;
        }
    }

    /* Text editor path, Load and Save controls. */
    if (app == 6 && y >= w->y + GUI_TITLE_HEIGHT) {
        int ex = w->x + 16;
        int path_y = w->y + 75;
        int path_w = w->w - 180;
        int button_x = ex + path_w + 8;

        if (y >= path_y && y < path_y + 27 &&
            x >= ex && x < ex + path_w) {
            /*
             * Start a fresh path entry when the user clicks
             * the path field. The default path remains visible
             * until the field is clicked.
             */
            gui_editor_path[0] = '\0';
            gui_editor_path_focus = 1;
            gui_redraw_needed = 1;
            return;
        }

        if (y >= path_y && y < path_y + 27 &&
            x >= button_x && x < button_x + 58) {
            char content[256];
            uint32_t length = 0;

            if (vfs_read_file(
                    gui_editor_path,
                    content,
                    sizeof(content),
                    &length) &&
                dvted_load(&gui_editor, content, length) == 0) {
                dvted_mark_clean(&gui_editor);
                gui_copy_message(
                    gui_app_manager_message,
                    "EDITOR FILE LOADED"
                );
            } else {
                gui_copy_message(
                    gui_app_manager_message,
                    "LOAD FAILED - CHECK FILE PATH"
                );
            }

            gui_editor_path_focus = 0;
            gui_redraw_needed = 1;
            return;
        }

        if (y >= path_y && y < path_y + 27 &&
            x >= button_x + 64 && x < button_x + 122) {
            char content[256];

            size_t length = dvted_copy_out(
                &gui_editor,
                content,
                sizeof(content)
            );

            if (length != (size_t)-1 &&
                vfs_write_file(gui_editor_path, content)) {
                dvted_mark_clean(&gui_editor);
                gui_copy_message(
                    gui_app_manager_message,
                    "EDITOR FILE SAVED TO DISK"
                );
            } else {
                gui_copy_message(
                    gui_app_manager_message,
                    "SAVE FAILED - CHECK PATH OR FILE SIZE"
                );
            }

            gui_editor_path_focus = 0;
            gui_redraw_needed = 1;
            return;
        }

        gui_editor_path_focus = 0;
        gui_redraw_needed = 1;
    }


    if (app == 4 && y >= w->y + GUI_TITLE_HEIGHT) {
        gui_app_search_focus = 0;

        /* Search field click */
        int search_x = w->x + 18;
        int search_y = w->y + 82;

        if (x >= search_x &&
            x < w->x + w->w - 18 &&
            y >= search_y &&
            y < search_y + 26) {

            gui_app_search_focus = 1;
            gui_app_manager_message[0] = '\0';
            gui_redraw_needed = 1;
            return;
        }

        gui_app_manager_refresh();

        /* Install / Remove buttons */
        for (int row = 0; row < gui_app_visible_count; row++) {
            int row_y = w->y + 119 + row * 38;
            int button_x = w->x + w->w - 94;

            if (y < row_y || y >= row_y + 34)
                continue;

            if (x < button_x || x >= button_x + 78)
                continue;

            int index = gui_app_visible_indices[row];
            packages_app_info_t info;

            if (!packages_app_get((uint32_t)index, &info))
                return;

            if (info.installed) {
                int result =
                    packages_app_remove_index((uint32_t)index);

                if (result == 1)
                    gui_app_manager_message[0] = '\0',
                    gui_copy_message(
                        gui_app_manager_message,
                        "APPLICATION REMOVED FROM DISK REGISTRY");
                else if (result == -2)
                    gui_copy_message(
                        gui_app_manager_message,
                        "SYSTEM TERMINAL IS PROTECTED");
                else if (result == -1)
                    gui_copy_message(
                        gui_app_manager_message,
                        "DISK SAVE FAILED - STILL INSTALLED");
                else
                    gui_copy_message(
                        gui_app_manager_message,
                        "APPLICATION WAS NOT INSTALLED");
            } else {
                int result =
                    packages_app_install_index((uint32_t)index);

                if (result == 1)
                    gui_copy_message(
                        gui_app_manager_message,
                        "INSTALL RECORD SAVED TO DISK");
                else if (result == -1)
                    gui_copy_message(
                        gui_app_manager_message,
                        "DISK SAVE FAILED - NOT INSTALLED");
                else
                    gui_copy_message(
                        gui_app_manager_message,
                        "APPLICATION ALREADY INSTALLED");
            }

            gui_redraw_needed = 1;
            return;
        }
    }

    if (y < w->y + GUI_TITLE_HEIGHT) {
        if (x >= right - 22) {
            gui_close_app(app);
            gui_redraw_needed = 1;
            return;
        }

        if (x >= right - 46) {
            if (!w->maximized) {
                w->old_x = w->x;
                w->old_y = w->y;
                w->old_w = w->w;
                w->old_h = w->h;

                w->x = 5;
                w->y = 65;
                w->w = sw - 10;
                w->h = sh - 108;
                w->maximized = 1;
            } else {
                w->x = w->old_x;
                w->y = w->old_y;
                w->w = w->old_w;
                w->h = w->old_h;
                w->maximized = 0;
            }
            gui_redraw_needed = 1;
            return;
        }

        if (x >= right - 69) {
            w->minimized = 1;
            gui_active_app = -1;
            gui_redraw_needed = 1;
            return;
        }

        if (!w->maximized) {
            gui_dragging = 1;
            gui_drag_x = x - w->x;
            gui_drag_y = y - w->y;
        }
    }
}

void gui_handle_mouse(int x, int y, uint8_t buttons)
{
    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();

    if (sw <= 0 || sh <= 0)
        return;

    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= sw) x = sw - 1;
    if (y >= sh) y = sh - 1;

    int moved = (x != gui_mouse_x || y != gui_mouse_y);
    int left_now = (buttons & 1) != 0;
    int pressed = left_now && !(gui_old_buttons & 1);
    int drawn = 0;

    framebuffer_frame_begin();

    gui_mouse_x = x;
    gui_mouse_y = y;
    gui_redraw_needed = 0;

    if (!left_now)
        gui_dragging = 0;

    if (pressed)
        gui_handle_click(x, y);

    if (gui_redraw_needed) {
        gui_draw();
        drawn = 1;
    } else if (!pressed && left_now &&
               gui_dragging && gui_active_app >= 0) {
        gui_window_t *w = &gui_windows[gui_active_app];

        int new_x = x - gui_drag_x;
        int new_y = y - gui_drag_y;

        if (new_x + w->w > sw)
            new_x = sw - w->w;

        if (new_y + w->h > sh - GUI_TASKBAR_HEIGHT)
            new_y = sh - GUI_TASKBAR_HEIGHT - w->h;

        if (new_x < 0) new_x = 0;
        if (new_y < 62) new_y = 62;

        if (new_x != w->x || new_y != w->y) {
            if (gui_drag_bg_valid) {
                /* Cursor off, old window off, new window on, cursor on. */
                gui_restore_mouse();
                gui_restore_drag_background();
                w->x = new_x;
                w->y = new_y;
                gui_draw_one_window(gui_active_app);
                gui_draw_mouse();
            } else {
                /* No snapshot: rebuild the frame rather than leave a copy. */
                w->x = new_x;
                w->y = new_y;
                gui_draw();
            }
            drawn = 1;
        }
    }

    if (!drawn && moved) {
        gui_restore_mouse();
        gui_draw_mouse();
    }

    gui_old_buttons = buttons;
    gui_mouse_buttons = buttons;

    framebuffer_frame_end();
}

int gui_accepts_keyboard(void)
{
    return gui_active_app == 0 &&
           gui_windows[0].open &&
           !gui_windows[0].minimized;
}


int gui_app_manager_accepts_keyboard(void)
{
    return gui_active_app == 4 &&
           gui_windows[4].open &&
           !gui_windows[4].minimized &&
           gui_app_search_focus;
}

void gui_app_manager_handle_key(char key)
{
    if (!gui_app_manager_accepts_keyboard())
        return;

    int length = 0;

    while (gui_app_search[length])
        length++;

    if (key == '\n') {
        gui_app_search_focus = 0;
        gui_redraw_needed = 1;
        gui_draw();
        return;
    }

    if (key == '\b') {
        if (length > 0)
            gui_app_search[length - 1] = '\0';
    } else if (key >= 32 && key <= 126 &&
               length < GUI_APP_SEARCH_SIZE - 1) {
        gui_app_search[length] = gui_app_lower(key);
        gui_app_search[length + 1] = '\0';
    } else {
        return;
    }

    gui_app_manager_refresh();
    gui_draw();
}



/*
 * Return 1 when a built-in application consumed the key.
 * Terminal and Application Manager retain their existing handlers.
 */
int gui_handle_key(char key)
{
    if (gui_active_app == 5 &&
        gui_windows[5].open &&
        !gui_windows[5].minimized) {

        if (dvcalc_key(&gui_calculator, (unsigned char)key)) {
            gui_draw();
            return 1;
        }

        return 0;
    }

    if (gui_active_app != 6 ||
        !gui_windows[6].open ||
        gui_windows[6].minimized)
        return 0;

    gui_editor_initialize();

    if (gui_editor_path_focus) {
        int n = 0;

        while (gui_editor_path[n] &&
               n < (int)sizeof(gui_editor_path) - 1)
            n++;

        if (key == '\n') {
            gui_editor_path_focus = 0;
        } else if (key == '\b') {
            if (n > 0)
                gui_editor_path[n - 1] = '\0';
        } else if (key >= 32 && key <= 126 &&
                   n < (int)sizeof(gui_editor_path) - 1) {
            gui_editor_path[n] = key;
            gui_editor_path[n + 1] = '\0';
        } else {
            return 0;
        }

        gui_draw();
        return 1;
    }

    if (key == KEY_UP) {
        dvted_up(&gui_editor);
    } else if (key == KEY_DOWN) {
        dvted_down(&gui_editor);
    } else if (key == KEY_PAGEUP) {
        for (int i = 0; i < 8; i++)
            dvted_up(&gui_editor);
    } else if (key == KEY_PAGEDOWN) {
        for (int i = 0; i < 8; i++)
            dvted_down(&gui_editor);
    } else if (key == '\b') {
        dvted_backspace(&gui_editor);
    } else if (key == '\n') {
        dvted_insert(&gui_editor, '\n');
    } else if (key >= 32 && key <= 126) {
        dvted_insert(&gui_editor, key);
    } else {
        return 0;
    }

    gui_draw();
    return 1;
}

