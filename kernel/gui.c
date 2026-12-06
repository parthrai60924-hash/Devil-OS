#include <stdint.h>

#include "gui.h"
#include "battery.h"
#include "boot_screen.h"
#include "framebuffer.h"
#include "scheduler.h"
#include "shell.h"
#include "packages.h"
#include "dv_calc.h"
#include "dv_ted.h"
#include "vfs.h"
#include "keyboard.h"
#include "network.h"
#include "audio.h"
#include "vga.h"
#include "mouse.h"
#include "pci.h"
#include "memory.h"

#define BG          0x040B16
#define BG_BLUE     0x0B1D33
#define PANEL       0x0A1627
#define PANEL_LIGHT 0x101F33
#define CYAN        0x26BFFF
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
static unsigned desktop_wallpaper = 1;

static const struct wallpaper {
    const char *name;
    uint32_t sky, horizon, ridge, foreground;
} wallpapers[] = {
    { "SOLID NAVY", 0, 0, 0, 0 },
    { "DEVIL OS", 0, 0, 0, 0 },
    { "ARCTIC GLOW", 0x061529, 0x256d89, 0x18415a, 0x091a2c },
    { "VIOLET DUSK", 0x1a1033, 0x89538e, 0x522b6a, 0x251740 },
    { "EMBER RIDGE", 0x2c162c, 0xbb5540, 0x66313c, 0x301926 },
    { "JADE TIDE", 0x081e28, 0x388e82, 0x1d5860, 0x0b2d36 },
    { "LUNAR BLUE", 0x0b1026, 0x4f6e9d, 0x394c72, 0x202a49 },
    { "DESERT DAWN", 0x33293d, 0xb98663, 0x925a58, 0x453040 },
    { "ORCHID SKY", 0x1b153b, 0xb77d9a, 0x69365e, 0x322345 },
    { "FOREST MIST", 0x102821, 0x568572, 0x29564b, 0x122f31 },
    { "ELECTRIC SEA", 0x101735, 0x297ba8, 0x1f4a86, 0x132b59 },
    { "COPPER HAZE", 0x2c1a22, 0x9e6e56, 0x623e42, 0x321f32 },
    { "PLUM TWILIGHT", 0x251536, 0x94598c, 0x543b79, 0x231e53 },
    { "FROST VALLEY", 0x162537, 0x92acba, 0x475e76, 0x22384b }
};

enum { WALLPAPER_COUNT = sizeof(wallpapers) / sizeof(wallpapers[0]) };
static const char wallpaper_codes[] = "0123456789ABCD";
_Static_assert(sizeof(wallpaper_codes) - 1 == WALLPAPER_COUNT, "Wallpaper codes must match presets");
static int clock_twelve_hour;
static unsigned desktop_accent;
static const uint32_t desktop_accents[] = { CYAN, 0x93a2ff, 0x4eddb5 };
enum { DESKTOP_ACCENTS = sizeof(desktop_accents) / sizeof(desktop_accents[0]) };

static const char preferences_path[] = "/.devil-appearance";
static const char preferences_prefix[] = "DEVIL-UI-1:";
static const char *preferences_status;

static int wallpaper_index(char code)
{
    for (unsigned i = 0; i < WALLPAPER_COUNT; i++)
        if (wallpaper_codes[i] == code)
            return (int)i;
    return -1;
}

static int valid_preferences(const char *data, uint32_t length)
{
    const unsigned prefix_length = sizeof(preferences_prefix) - 1;
    if (length != prefix_length + 3)
        return 0;

    for (unsigned i = 0; i < prefix_length; i++)
        if (data[i] != preferences_prefix[i])
            return 0;

    return wallpaper_index(data[prefix_length]) >= 0 &&
           data[prefix_length + 1] >= '0' &&
           data[prefix_length + 1] < '0' + DESKTOP_ACCENTS &&
           (data[prefix_length + 2] == '0' || data[prefix_length + 2] == '1');
}

void gui_load_preferences(void)
{
    char data[256];
    uint32_t length;
    if (!vfs_read_file(preferences_path, data, sizeof(data), &length) ||
        !valid_preferences(data, length))
        return;

    const unsigned first = sizeof(preferences_prefix) - 1;
    desktop_wallpaper = (unsigned)wallpaper_index(data[first]);
    desktop_accent = data[first + 1] - '0';
    clock_twelve_hour = data[first + 2] == '1';
    preferences_status = "SAVED PREFERENCES LOADED";
}

static void gui_save_preferences(void)
{
    char existing[256];
    uint32_t length;
    if (vfs_read_file(preferences_path, existing, sizeof(existing), &length) &&
        !valid_preferences(existing, length)) {
        preferences_status = "SETTINGS FILE CONFLICT";
        return;
    }

    const unsigned first = sizeof(preferences_prefix) - 1;
    char data[sizeof(preferences_prefix) + 3];
    for (unsigned i = 0; i < first; i++)
        data[i] = preferences_prefix[i];
    data[first] = wallpaper_codes[desktop_wallpaper];
    data[first + 1] = (char)('0' + desktop_accent);
    data[first + 2] = clock_twelve_hour ? '1' : '0';
    data[first + 3] = '\0';

    preferences_status = vfs_write_file(preferences_path, data)
        ? "SAVED TO DISK"
        : "SAVE FAILED - DISK UNAVAILABLE OR FULL";
}

static char system_clock[9] = "--:--:--";
static char system_date[9] = "--/--/--";

/* GUI_ALPHA_32_WINDOW_MANAGER */
#define GUI_APP_COUNT 8
#define GUI_SYSTEM_MONITOR 7

enum { MONITOR_SAMPLES = 24, MENU_WIDTH = 270, MENU_FIRST_ROW = 54, MENU_ROW_HEIGHT = 23,
       MENU_HEIGHT = MENU_FIRST_ROW + (GUI_APP_COUNT + 1) * MENU_ROW_HEIGHT + 8 };
static uint8_t monitor_memory_history[MONITOR_SAMPLES];
static unsigned monitor_memory_count;
static unsigned monitor_memory_next;
#define GUI_TITLE_HEIGHT 30
#define GUI_TASKBAR_HEIGHT 42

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
    "TEXT EDITOR",
    "SYSTEM MONITOR"
};

static int gui_active_app = -1;
static int gui_start_menu_open = 0;
static int gui_restart_confirm;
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
static int gui_show_browsers;
static unsigned gui_selected_browser;

enum {
    BROWSER_TAB_WIDTH = 91,
    BROWSER_TAB_Y = 40,
    BROWSER_TAB_HEIGHT = 23,
    BROWSER_LIST_Y = 73,
    BROWSER_COLUMNS = 2
};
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
         i < count && gui_app_visible_count < GUI_PACKAGE_MAX;
         i++) {

        packages_app_info_t info;

        if (!packages_app_get(i, &info) || packages_app_is_browser(info.name))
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
static size_t gui_editor_top;
static size_t gui_editor_left;
static int gui_editor_replace_pending;
static const char *gui_editor_status;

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
static void gui_draw_task_window(gui_window_t *w);
static void gui_draw_launchers(void);
static void gui_draw_file_icon(int x, int y, int directory);
static void gui_draw_start_menu(void);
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

static uint32_t wallpaper_mix(uint32_t a, uint32_t b, unsigned fraction)
{
    unsigned inverse = 256 - fraction;
    uint32_t rb = (((a & 0xff00ffu) * inverse + (b & 0xff00ffu) * fraction)
                   >> 8) & 0xff00ffu;
    uint32_t g = (((a & 0x00ff00u) * inverse + (b & 0x00ff00u) * fraction)
                  >> 8) & 0x00ff00u;
    return rb | g;
}

static int wallpaper_relief(int t, int period)
{
    int n = t % (2 * period);
    return n <= period ? n : 2 * period - n;
}

static void draw_landscape(int width, int height, unsigned index)
{
    const struct wallpaper *palette = &wallpapers[index];
    for (int y = 0; y < height; y++)
        rectangle(0, y, width, 1, wallpaper_mix(palette->sky, palette->horizon,
                                               (unsigned)y * 256 / height));

    for (int band = 0; band < 3; band++) {
        uint32_t color = wallpaper_mix(palette->ridge, palette->foreground, band * 128);
        for (int x = 0; x < width; x += 2) {
            int u = x * 512 / width;
            int a = wallpaper_relief(u + 29 * band + 13 * (int)index, 77 + 7 * band);
            int b = wallpaper_relief(2 * u + 53 * band + 3 * (int)index, 49);
            int crest = (index % 2 ? a * a / 80 : a) + b / ((int)(index % 3) + 2);
            int y = (164 + 32 * band - crest / 2) * height / 256;
            rectangle(x, y, 2, height - y, color);
        }
    }
}

static void draw_background(int sw, int sh)
{
    if (desktop_wallpaper >= 2) {
        draw_landscape(sw, sh, desktop_wallpaper);
        return;
    }

    rectangle(0, 0, sw, sh, DEVIL_ART_BACKGROUND);
    if (desktop_wallpaper == 1) {
        int work_height = sh - GUI_TASKBAR_HEIGHT;
        int top = work_height / 20;
        int left = sw / 5;
        int right = sw - sw / 30;
        devil_brand_draw((left + right) / 2, top, right - left,
                         work_height - 2 * top);
    }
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

static unsigned host_battery_level;
static char host_power_source;
static int native_battery_enabled,native_battery_valid;
static unsigned native_battery_level;
void gui_enable_native_battery(void){native_battery_enabled=1;}
void gui_refresh_native_battery(void){
    if(!native_battery_enabled)return;
    battery_info b;
    native_battery_valid=battery_read(&b);
    if(native_battery_valid)native_battery_level=b.percent;
}

static void battery_fw_select(uint16_t item)
{
    __asm__ volatile ("outw %0, %w1" : : "a"(item), "Nd"(0x510));
}

static unsigned battery_fw_read(unsigned bytes)
{
    unsigned value = 0;
    for (unsigned i = 0; i < bytes; i++) {
        uint8_t data;
        __asm__ volatile ("inb %w1, %0" : "=a"(data) : "Nd"(0x511));
        value = (value << 8) | data;
    }
    return value;
}

static void read_host_battery(void)
{
    battery_fw_select(0);
    if (battery_fw_read(4) != 0x51454d55u)
        return;
    battery_fw_select(0x19);
    unsigned count = battery_fw_read(4);
    if (count > 512)
        return;

    static const char name[] = "opt/devil/battery";
    for (unsigned i = 0; i < count; i++) {
        unsigned size = battery_fw_read(4);
        unsigned selector = battery_fw_read(2);
        battery_fw_read(2);
        int match = 1;
        for (unsigned j = 0; j < 56; j++) {
            unsigned byte = battery_fw_read(1);
            if (j < sizeof(name) && byte != (unsigned char)name[j])
                match = 0;
        }
        if (!match)
            continue;
        if (size < 2 || size > 5 || selector < 0x20 || selector >= 0x4000)
            return;

        battery_fw_select(selector);
        unsigned source = battery_fw_read(1);
        if (source != 'A' && source != 'B')
            return;
        unsigned level = 0, digits = 0;
        for (unsigned j = 1; j < size; j++) {
            unsigned byte = battery_fw_read(1);
            if (!byte && j == size - 1)
                break;
            if (byte < '0' || byte > '9' || digits == 3)
                return;
            level = level * 10 + byte - '0';
            digits++;
        }
        if (digits && level <= 100) {
            host_battery_level = level;
            host_power_source = source;
        }
        return;
    }
}

void gui_init(void)
{
    if(native_battery_enabled)gui_refresh_native_battery();
    else read_host_battery();
    gui_console_clear();
    gui_start_menu_open = 0;

    for (int i = 0; i < GUI_APP_COUNT; i++) {
        gui_windows[i].open = 0;
        gui_windows[i].minimized = 0;
        gui_windows[i].maximized = 0;
    }

    dvcalc_init(&gui_calculator);
    gui_calculator_ready = 1;
    gui_editor_initialize();
    gui_active_app = -1;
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

enum {
    CLOCK_WIDTH = 130, BATTERY_WIDTH = 108, FILES_PIN_X = 149, FILES_PIN_WIDTH = 66,
    TASK_BUTTON_START = 225, TASK_BUTTON_GAP = 4
};

static void draw_taskbar_clock(int sw, int sh)
{
    int left = sw - CLOCK_WIDTH;
    int top = sh - GUI_TASKBAR_HEIGHT;
    rectangle(left, top + 2, CLOCK_WIDTH, GUI_TASKBAR_HEIGHT - 2, PANEL);
    rectangle(left, top + 8, 1, GUI_TASKBAR_HEIGHT - 16, BORDER);
    if (clock_twelve_hour && system_clock[0] >= '0' && system_clock[0] <= '2') {
        int hour = (system_clock[0] - '0') * 10 + system_clock[1] - '0';
        int dial_hour = hour % 12;
        if (!dial_hour)
            dial_hour = 12;
        char clock[] = {
            dial_hour < 10 ? ' ' : (char)('0' + dial_hour / 10),
            (char)('0' + dial_hour % 10), ':',
            system_clock[3], system_clock[4], '\0'
        };
        draw_text(left + 22, top + 5, clock, WHITE, 2);
        draw_text(left + 88, top + 11, hour < 12 ? "AM" : "PM", MUTED, 1);
    } else {
        draw_text(left + 17, top + 5, system_clock, WHITE, 2);
    }
    draw_text(left + 41, top + 24, system_date, MUTED, 1);
}

static void draw_taskbar_battery(int sw, int sh)
{
    int x = sw - CLOCK_WIDTH - BATTERY_WIDTH;
    int y = sh - GUI_TASKBAR_HEIGHT;
    if (sw < 640) {
        x = sw - BATTERY_WIDTH - 8;
        y = 8;
    }

    rectangle(x, y + 2, BATTERY_WIDTH, GUI_TASKBAR_HEIGHT - 4, PANEL);
    draw_outline(x + 7, y + 9, 18, 9, MUTED);
    rectangle(x + 25, y + 11, 2, 5, MUTED);
    unsigned level_value=native_battery_enabled?native_battery_level:host_battery_level;
    if (native_battery_enabled?!native_battery_valid:!host_power_source) {
        draw_text(x + 33, y + 10, "NO DATA", MUTED, 1);
        draw_text(x + 7, y + 25, native_battery_enabled?"SMART BATTERY":"HOST BATTERY", MUTED, 1);
        return;
    }

    char level[24];
    number_to_text(level_value, level);
    unsigned digits = level_value >= 100 ? 3 : level_value >= 10 ? 2 : 1;
    uint32_t color = level_value <= 15 ? ORANGE : GREEN;
    rectangle(x + 9, y + 11, 14 * level_value / 100, 5, color);
    draw_text(x + 33, y + 10, level, WHITE, 1);
    draw_text(x + 33 + digits * 6, y + 10, "%", WHITE, 1);
    draw_text(x + 7, y + 25, native_battery_enabled ? "SMART BATTERY" : host_power_source == 'A' ? "MAC AC AT BOOT" : "MAC BAT AT BOOT",
              MUTED, 1);
}

static int task_button_width(int screen_width)
{
    int count = 0;
    for (int i = 0; i < GUI_APP_COUNT; i++)
        if (gui_windows[i].open)
            count++;

    int available = screen_width - CLOCK_WIDTH - (screen_width >= 640 ? BATTERY_WIDTH : 0) - TASK_BUTTON_START - 8;
    int width = count ? available / count - TASK_BUTTON_GAP : 90;
    return width < 90 ? width : 90;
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

    /* Desktop wallpaper */
    draw_background(sw, sh);

    /* Desktop application icons */
    gui_draw_launchers();

    /* Bottom taskbar */
    rectangle(0, sh - GUI_TASKBAR_HEIGHT,
              sw, GUI_TASKBAR_HEIGHT, PANEL);

    rectangle(0, sh - GUI_TASKBAR_HEIGHT,
              sw, 1, desktop_accents[desktop_accent]);

    /* Start button */
    rectangle(12, sh - 35, 126, 28,
              gui_start_menu_open ? BG_BLUE : PANEL_LIGHT);

    draw_outline(12, sh - 35, 126, 28, desktop_accents[desktop_accent]);
    rectangle(21, sh - 27, 11, 11, CYAN);
    rectangle(24, sh - 24, 5, 5, PANEL);
    draw_text(40, sh - 26, "DEVIL OS", WHITE, 1);


    rectangle(FILES_PIN_X, sh - 35, FILES_PIN_WIDTH, 28, PANEL_LIGHT);
    draw_outline(FILES_PIN_X, sh - 35, FILES_PIN_WIDTH, 28, BORDER);
    draw_text(FILES_PIN_X + 17, sh - 25, "FILES", WHITE, 1);

    draw_taskbar_battery(sw, sh);
    draw_taskbar_clock(sw, sh);

    /* Existing windows remain fully functional */
    gui_draw_windows();

    /* Menu is drawn above desktop windows */
    gui_draw_start_menu();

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

    draw_taskbar_clock(sw, sh);
    if(native_battery_enabled&&sw>=640)draw_taskbar_battery(sw,sh);

    gui_draw_mouse();
    framebuffer_frame_end();
}

static void monitor_metric(int x, int y, int width, const char *label, uint64_t value)
{
    char number[24];
    number_to_text(value, number);
    draw_text_limit(x, y, label, MUTED, 1, width / 6);
    draw_text_limit(x, y + 14, number, WHITE, 2, width / 12);
}

static void gui_draw_system_monitor(const gui_window_t *window)
{
    const uint64_t bytes_per_mib = 1024 * 1024;
    uint64_t total = memory_get_total_allocatable_bytes();
    uint64_t used = memory_get_used_bytes();
    uint64_t free = memory_get_free_bytes();
    scheduler_stats_t stats;
    scheduler_get_snapshot(0, 0, &stats);

    int x = window->x + 16;
    int y = window->y + 41;
    int width = window->w - 32;
    int column = width / 3;
    int chart_y = y + 143;
    int chart_height = window->y + window->h - chart_y - 17;

    rectangle(x - 4, y - 4, width + 8, window->h - 45, PANEL);
    if (total) {
        monitor_metric(x, y, column, "PMM USED MIB", used / bytes_per_mib);
        monitor_metric(x + column, y, column, "PMM FREE MIB", free / bytes_per_mib);
        monitor_metric(x + 2 * column, y, column, "PMM TOTAL MIB", total / bytes_per_mib);
    } else {
        draw_text(x, y + 13, "PHYSICAL MEMORY COUNTERS UNAVAILABLE", MUTED, 1);
    }

    rectangle(x, y + 42, width, 1, BORDER);
    monitor_metric(x, y + 51, column, "RUNNING TASKS", stats.running);
    monitor_metric(x + column, y + 51, column, "READY TASKS", stats.ready);
    monitor_metric(x + 2 * column, y + 51, column, "CONTEXT SWITCHES", stats.context_switches);

    if (width >= 410) {
        char pci_total[24];
        number_to_text(pci_device_count(), pci_total);
        draw_text(x + width - 124, y + 99, "PCI DEVICES", MUTED, 1);
        draw_text(x + width - 49, y + 99, pci_total, WHITE, 1);
    }
    const char *adapter = network_adapter_id();
    draw_text(x, y + 99, "NETWORK", MUTED, 1);
    if (adapter) {
        draw_text(x + 57, y + 99, adapter, WHITE, 1);
        const dhcp_lease_t *lease = network_lease();
        if (lease) {
            char address[16];
            network_format_ipv4(lease->address, address);
            draw_text(x + 123, y + 99, address, WHITE, 1);
        } else {
            draw_text_limit(x + 123, y + 99, network_status(), MUTED, 1,
                            (width - 255) / 6);
        }
    } else {
        draw_text(x + 57, y + 99, "NO PCI ETHERNET ADAPTER", MUTED, 1);
    }

    draw_text(x, chart_y - 14, "PHYSICAL PAGE USE / 24 SAMPLES", CYAN, 1);
    if (chart_height < 15)
        return;
    rectangle(x, chart_y, width, chart_height, BG);
    draw_outline(x, chart_y, width, chart_height, BORDER);
    rectangle(x + 1, chart_y + chart_height / 2, width - 2, 1, BORDER);

    for (unsigned sample = 1; sample < monitor_memory_count; sample++) {
        unsigned slot = (monitor_memory_next + MONITOR_SAMPLES - monitor_memory_count + sample)
                        % MONITOR_SAMPLES;
        unsigned prior = (slot + MONITOR_SAMPLES - 1) % MONITOR_SAMPLES;
        int right = x + (width - 3) * (int)sample / (MONITOR_SAMPLES - 1) + 1;
        int left = x + (width - 3) * (int)(sample - 1) / (MONITOR_SAMPLES - 1) + 1;
        int bottom = chart_y + chart_height - 2;
        draw_line(left, bottom - (chart_height - 3) * monitor_memory_history[prior] / 100,
                  right, bottom - (chart_height - 3) * monitor_memory_history[slot] / 100,
                  CYAN);
    }
}

void gui_update_dynamic(void)
{
    uint64_t total = memory_get_total_allocatable_bytes();
    if (total) {
        uint64_t used = memory_get_used_bytes();
        monitor_memory_history[monitor_memory_next] = used >= total ? 100 : used * 100 / total;
        monitor_memory_next = (monitor_memory_next + 1) % MONITOR_SAMPLES;
        if (monitor_memory_count < MONITOR_SAMPLES)
            monitor_memory_count++;
    }

    int app = gui_active_app;
    if ((app != 1 && app != GUI_SYSTEM_MONITOR) || gui_dragging || gui_start_menu_open)
        return;

    gui_window_t *monitor = &gui_windows[app];
    if (!monitor->open || monitor->minimized)
        return;

    framebuffer_frame_begin();
    gui_restore_mouse();
    if (app == GUI_SYSTEM_MONITOR)
        gui_draw_system_monitor(monitor);
    else
        gui_draw_task_window(monitor);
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
        "TERMINAL",
        "TASKS",
        "FILES",
        "SETTINGS",
        "APPS",
        "CALC",
        "EDITOR",
        "MONITOR"
    };

    static const uint32_t colors[GUI_APP_COUNT] = {
        CYAN, BLUE, GREEN, ORANGE, CYAN, BLUE, GREEN, CYAN
    };

    static const char *symbols[GUI_APP_COUNT] = {
        "T", "TM", "F", "S", "A", "C", "E", "M"
    };

    for (int i = 0; i < GUI_APP_COUNT; i++) {
        int column = i / 4;
        int row = i % 4;

        int x = 28 + column * 116;
        int y = 58 + row * 96;

        if (i == 2 || i == 6) {
            gui_draw_file_icon(x + 21, y + 12, i == 2);
        } else {
            rectangle(x + 17, y + 8, 42, 38, BG_BLUE);
            draw_outline(x + 17, y + 8, 42, 38, colors[i]);
            draw_text_limit(x + 23, y + 23, symbols[i], WHITE, 2, 5);
        }

        int label_length = 0;
        while (labels[i][label_length])
            label_length++;
        draw_text_limit(x + 38 - 3 * label_length, y + 52,
                        labels[i], WHITE, 1, 14);
    }
}

static void gui_draw_start_menu(void)
{
    if (!gui_start_menu_open)
        return;

    int sh = (int)framebuffer_height();

    int x = 12;
    int h = MENU_HEIGHT;
    int y = sh - GUI_TASKBAR_HEIGHT - h - 8;
    int w = MENU_WIDTH;

    rectangle(x + 5, y + 5, w, h, 0x030914);
    rectangle(x, y, w, h, PANEL);
    draw_outline(x, y, w, h, CYAN);

    rectangle(x + 1, y + 1, w - 2, 42, PANEL_LIGHT);

    draw_text(x + 16, y + 15, "DEVIL OS", CYAN, 2);

    for (int i = 0; i < GUI_APP_COUNT; i++) {
        int row_y = y + MENU_FIRST_ROW + i * MENU_ROW_HEIGHT;

        rectangle(x + 10, row_y, w - 20, MENU_ROW_HEIGHT - 3,
                  i == gui_active_app ? BG_BLUE : PANEL);

        rectangle(x + 17, row_y + 7, 11, 11,
                  i == 0 ? CYAN :
                  i == 1 ? BLUE :
                  i == 2 ? GREEN :
                  i == 3 ? ORANGE : CYAN);

        draw_text_limit(x + 38, row_y + 9,
                        gui_app_names[i], WHITE, 1, 35);
    }

    int restart_y = y + MENU_FIRST_ROW + GUI_APP_COUNT * MENU_ROW_HEIGHT;
    rectangle(x + 10, restart_y, w - 20, MENU_ROW_HEIGHT - 3, PANEL_LIGHT);
    const char *restart_label = gui_editor.dirty ? "SAVE EDITOR CHANGES TO RESTART" :
                                gui_restart_confirm ? "CLICK AGAIN TO RESTART" : "RESTART";
    draw_text(x + 17, restart_y + 7, restart_label, ORANGE, 1);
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

enum { FILE_LIST_TOP = 78, FILE_ROW_HEIGHT = 68, FILE_LIST_ROW = 25, FILE_FOOTER = 48,
       FILE_SIDEBAR = 136, FILE_INSET = 18, FILE_HISTORY_MAX = 12,
       FILE_TOOL_WIDTH = 42, FILE_TOOL_STEP = 46 };

static char gui_file_history[FILE_HISTORY_MAX][64] = { "/" };
static unsigned gui_file_position;
static unsigned gui_file_history_count = 1;
static unsigned gui_files_page;
static unsigned gui_file_selection;
static const char *gui_files_status;
static vfs_directory_item_t gui_file_items[VFS_DIRECTORY_LIMIT];
static unsigned gui_file_order[VFS_DIRECTORY_LIMIT];
static unsigned gui_file_count;
static unsigned gui_file_total;
static char gui_file_search[24];
static int gui_file_search_focused;
static int gui_file_list_view;
static int gui_file_show_hidden;
static int gui_file_sort_descending;
static int gui_file_folders_only;

static const char *gui_file_path(void)
{
    return gui_file_history[gui_file_position];
}

static int gui_file_name_order(const char *a, const char *b)
{
    while (*a && gui_app_lower(*a) == gui_app_lower(*b)) {
        a++;
        b++;
    }
    return (unsigned char)gui_app_lower(*a) - (unsigned char)gui_app_lower(*b);
}

static void gui_file_reset_selection(void)
{
    gui_files_page = 0;
    gui_file_selection = 0;
    gui_files_status = 0;
}

static void gui_file_refresh(void)
{
    if (!vfs_is_directory(gui_file_path())) {
        gui_file_history[0][1] = '\0';
        gui_file_history[0][0] = '/';
        gui_file_position = 0;
        gui_file_history_count = 1;
        gui_file_reset_selection();
    }

    gui_file_total = vfs_list_directory(gui_file_path(), gui_file_items,
                                       VFS_DIRECTORY_LIMIT);
    gui_file_count = 0;
    for (unsigned i = 0; i < gui_file_total; i++) {
        const vfs_directory_item_t *item = &gui_file_items[i];
        if ((!gui_file_show_hidden && item->name[0] == '.') ||
            (gui_file_folders_only && !item->directory) ||
            !gui_app_contains(item->name, gui_file_search))
            continue;

        unsigned position = gui_file_count++;
        while (position > 0) {
            const vfs_directory_item_t *a = &gui_file_items[i];
            const vfs_directory_item_t *b = &gui_file_items[gui_file_order[position - 1]];
            int order = gui_file_name_order(a->name, b->name);
            int before = a->directory != b->directory
                ? a->directory > b->directory
                : (gui_file_sort_descending ? order > 0 : order < 0);
            if (!before)
                break;
            gui_file_order[position] = gui_file_order[position - 1];
            position--;
        }
        gui_file_order[position] = i;
    }

    if (gui_file_selection >= gui_file_count)
        gui_file_selection = gui_file_count ? gui_file_count - 1 : 0;
}

static void gui_file_visit(const char *path)
{
    if (!gui_file_name_order(path, gui_file_path()))
        return;

    if (gui_file_position + 1 == FILE_HISTORY_MAX) {
        for (unsigned i = 1; i < FILE_HISTORY_MAX; i++)
            for (unsigned byte = 0; byte < sizeof(gui_file_history[i]); byte++)
                gui_file_history[i - 1][byte] = gui_file_history[i][byte];
        gui_file_position--;
    }

    gui_file_position++;
    gui_file_history_count = gui_file_position + 1;
    for (unsigned byte = 0; byte < sizeof(gui_file_history[0]); byte++) {
        gui_file_history[gui_file_position][byte] = path[byte];
        if (!path[byte])
            break;
    }
    gui_file_search[0] = '\0';
    gui_file_search_focused = 0;
    gui_file_reset_selection();
}

static void gui_file_step_history(int direction)
{
    if ((direction < 0 && gui_file_position == 0) ||
        (direction > 0 && gui_file_position + 1 == gui_file_history_count))
        return;

    unsigned next = gui_file_position + direction;
    if (!vfs_is_directory(gui_file_history[next])) {
        gui_files_status = "FOLDER UNAVAILABLE";
        return;
    }

    gui_file_position = next;
    gui_file_search[0] = '\0';
    gui_file_search_focused = 0;
    gui_file_reset_selection();
}

static int gui_file_row_height(void)
{
    return gui_file_list_view ? FILE_LIST_ROW : FILE_ROW_HEIGHT;
}

static int gui_file_rows(const gui_window_t *w)
{
    return gui_max(1, (w->h - FILE_LIST_TOP - FILE_FOOTER) / gui_file_row_height());
}

static int gui_file_columns(const gui_window_t *w)
{
    return gui_file_list_view ? 1 : gui_max(1, (w->w - FILE_SIDEBAR - FILE_INSET) / 106);
}

static void gui_draw_file_icon(int x, int y, int directory)
{
    if (directory) {
        rectangle(x + 2, y, 14, 6, 0x268aff);
        rectangle(x, y + 5, 34, 21, 0x1377d0);
        rectangle(x + 1, y + 9, 32, 16, 0x24a9ef);
    } else {
        rectangle(x + 6, y, 22, 27, 0x32658e);
        rectangle(x + 10, y + 7, 14, 1, WHITE);
        rectangle(x + 10, y + 12, 11, 1, WHITE);
        rectangle(x + 10, y + 17, 14, 1, WHITE);
    }
}

static int gui_file_search_x(const gui_window_t *w)
{
    return w->w - FILE_INSET - gui_min(174, (w->w - 180) / 2);
}

static void gui_draw_file_sidebar(const gui_window_t *w, int top)
{
    int x = w->x + FILE_INSET;
    int height = w->h - FILE_LIST_TOP - FILE_FOOTER;
    int row_height = (height - 4) / 5;
    rectangle(x, top, FILE_SIDEBAR - 28, height, PANEL_LIGHT);

    const char *choices[] = {
        "ROOT FOLDER",
        gui_file_list_view ? "VIEW: LIST" : "VIEW: GRID",
        gui_file_show_hidden ? "HIDDEN: SHOW" : "HIDDEN: HIDE",
        gui_file_sort_descending ? "SORT: Z-A" : "SORT: A-Z",
        gui_file_folders_only ? "ONLY FOLDERS" : "ALL TYPES"
    };
    for (int i = 0; i < 5; i++) {
        int y = top + 2 + i * row_height;
        rectangle(x + 4, y, FILE_SIDEBAR - 36, row_height - 2, BG_BLUE);
        draw_text(x + 9, y + (row_height - 7) / 2, choices[i], WHITE, 1);
    }
}

static void gui_draw_file_summary(const gui_window_t *w, int y)
{
    char count[24], total[24];
    number_to_text(gui_file_count, count);
    number_to_text(gui_file_total, total);
    int x = w->x + FILE_INSET;
    draw_text(x, y, "SHOWN", MUTED, 1);
    draw_text(x + 38, y, count, WHITE, 1);
    draw_text(x + 62, y, "TOTAL", MUTED, 1);
    draw_text(x + 100, y, total, WHITE, 1);

    if (gui_file_count) {
        const vfs_directory_item_t *entry = &gui_file_items[gui_file_order[gui_file_selection]];
        draw_text(x + 133, y, entry->directory ? "FOLDER" : "FILE", CYAN, 1);
        draw_text_limit(x + 183, y, entry->name, WHITE, 1, (w->w - 219) / 6);
    }
}

static void gui_draw_file_window(gui_window_t *w)
{
    int x = w->x + FILE_INSET;
    int y = w->y + 44;
    int columns = gui_file_columns(w);
    int page_size = columns * gui_file_rows(w);
    int cell_width = (w->w - FILE_SIDEBAR - FILE_INSET) / columns;
    gui_file_refresh();
    gui_files_page = gui_file_selection / page_size * page_size;

    static const char *labels[] = { "BACK", "FWD", "UP" };
    int available[] = { gui_file_position > 0,
                        gui_file_position + 1 < gui_file_history_count,
                        gui_file_path()[1] != '\0' };
    for (int i = 0; i < 3; i++) {
        int left = x + i * FILE_TOOL_STEP;
        rectangle(left, y - 5, FILE_TOOL_WIDTH, 21, available[i] ? BG_BLUE : PANEL_LIGHT);
        draw_text(left + 7, y + 2, labels[i], available[i] ? WHITE : MUTED, 1);
    }
    int address_x = x + 3 * FILE_TOOL_STEP;
    int search_x = w->x + gui_file_search_x(w);
    int address_width = search_x - address_x - 6;
    rectangle(address_x, y - 5, address_width, 21, PANEL_LIGHT);
    draw_text_limit(address_x + 8, y + 2, gui_file_path(), CYAN, 1,
                    (address_width - 16) / 6);
    int search_width = w->x + w->w - FILE_INSET - search_x;
    rectangle(search_x, y - 5, search_width, 21, PANEL_LIGHT);
    draw_outline(search_x, y - 5, search_width, 21, gui_file_search_focused ? CYAN : BORDER);
    draw_text_limit(search_x + 7, y + 2,
                    gui_file_search[0] ? gui_file_search : "FILTER FILES",
                    gui_file_search[0] ? WHITE : MUTED, 1, (search_width - 14) / 6);

    int top = w->y + FILE_LIST_TOP;
    int row_height = gui_file_row_height();
    gui_draw_file_sidebar(w, top);

    unsigned item = 0;
    for (; item < (unsigned)page_size && gui_files_page + item < gui_file_count; item++) {
        unsigned index = gui_files_page + item;
        const vfs_directory_item_t *entry = &gui_file_items[gui_file_order[index]];
        int item_x = w->x + FILE_SIDEBAR + (item % columns) * cell_width;
        int item_y = top + (item / columns) * row_height;
        if (index == gui_file_selection) {
            rectangle(item_x + 2, item_y, cell_width - 4, row_height - 2, BG_BLUE);
            draw_outline(item_x + 2, item_y, cell_width - 4, row_height - 2, BORDER);
        }
        if (gui_file_list_view) {
            char size[24];
            draw_text(item_x + 10, item_y + 8, entry->directory ? "DIR" : "FILE", CYAN, 1);
            draw_text_limit(item_x + 48, item_y + 8, entry->name, WHITE, 1,
                            (cell_width - 104) / 6);
            if (!entry->directory) {
                number_to_text(entry->size, size);
                draw_text(item_x + cell_width - 49, item_y + 8, size, MUTED, 1);
                draw_text(item_x + cell_width - 23, item_y + 8, "B", MUTED, 1);
            }
            continue;
        }
        gui_draw_file_icon(item_x + (cell_width - 34) / 2, item_y + 6, entry->directory);
        int length = 0;
        while (entry->name[length] && length < (cell_width - 8) / 6)
            length++;
        draw_text_limit(item_x + (cell_width - length * 6) / 2,
                        item_y + 37, entry->name, WHITE, 1, length);
        if (!entry->directory) {
            char size[24];
            number_to_text(entry->size, size);
            int digits = 0;
            while (size[digits])
                digits++;
            int left = item_x + (cell_width - (digits + 2) * 6) / 2;
            draw_text(left, item_y + 50, size, MUTED, 1);
            draw_text(left + (digits + 1) * 6, item_y + 50, "B", MUTED, 1);
        }
    }

    if (!item)
        draw_text(w->x + FILE_SIDEBAR + 10, top + 13,
                  gui_file_total ? "NO MATCHING ITEMS" : "EMPTY FOLDER", MUTED, 1);

    gui_draw_file_summary(w, w->y + w->h - 38);
    y = w->y + w->h - 21;
    draw_text(x, y, "PREV", gui_files_page ? WHITE : MUTED, 1);
    draw_text(x + 58, y, "NEXT", gui_files_page + page_size < gui_file_count ? WHITE : MUTED, 1);
    draw_text_limit(x + 114, y, gui_files_status ? gui_files_status : "TAB FILTER  ENTER OPENS",
                    gui_files_status ? ORANGE : MUTED, 1, (w->w - 150) / 6);
}

enum {
    SETTINGS_INSET = 18, SETTINGS_CONTROL_X = 122,
    SETTINGS_WALLPAPER_Y = 62, SETTINGS_ACCENT_Y = 100, SETTINGS_CLOCK_Y = 138,
    SETTINGS_OPTION_H = 24, SETTINGS_OPTION_W = 70, SETTINGS_OPTION_GAP = 5,
    SETTINGS_SWATCH_W = 40, SETTINGS_SAVE_WIDTH = 94
};

static void gui_settings_choice(int x, int y, int width, const char *label, int selected)
{
    rectangle(x, y, width, SETTINGS_OPTION_H, selected ? BG_BLUE : PANEL_LIGHT);
    if (selected)
        draw_outline(x, y, width, SETTINGS_OPTION_H, desktop_accents[desktop_accent]);
    draw_text(x + 7, y + 8, label, WHITE, 1);
}

enum { SOUND_CONTROL_Y = 327, SOUND_CONTROL_STEP = 40 };
static const char *sound_message;
static unsigned sound_input_peak;
static int sound_show_peak;

static void gui_draw_sound_settings(const gui_window_t *w)
{
    int x = w->x + SETTINGS_INSET;
    int y = w->y;
    int controls = x + SETTINGS_CONTROL_X;
    char volume[24];

    rectangle(x, y + 294, w->w - 2 * SETTINGS_INSET, 1, BORDER);
    draw_text(x, y + 306, "SOUND", WHITE, 1);
    draw_text_limit(controls, y + 306, audio_status(), MUTED, 1, (w->w - 166) / 6);
    draw_text(x, y + SOUND_CONTROL_Y + 8, "VOLUME %", MUTED, 1);
    gui_settings_choice(controls, y + SOUND_CONTROL_Y, 30, "-", 0);
    number_to_text(audio_volume(), volume);
    draw_text(controls + SOUND_CONTROL_STEP, y + SOUND_CONTROL_Y + 8, volume, WHITE, 1);
    gui_settings_choice(controls + 2 * SOUND_CONTROL_STEP, y + SOUND_CONTROL_Y, 30, "+", 0);
    gui_settings_choice(controls + 3 * SOUND_CONTROL_STEP, y + SOUND_CONTROL_Y, 65,
                        "TEST TONE", 0);
    gui_settings_choice(controls + 5 * SOUND_CONTROL_STEP, y + SOUND_CONTROL_Y, 65,
                        "MIC TEST", 0);

    if (sound_message)
        draw_text_limit(x, y + 358, sound_message, CYAN, 1, (w->w - 40) / 6);
    if (sound_show_peak) {
        char peak[24];
        number_to_text(sound_input_peak, peak);
        draw_text(controls, y + 358, peak, WHITE, 1);
    }
}

static void gui_sound_click(int x)
{
    sound_show_peak = 0;
    if (x >= 0 && x < 30) {
        audio_adjust_volume(-10);
        sound_message = "OUTPUT VOLUME UPDATED";
    } else if (x >= 2 * SOUND_CONTROL_STEP && x < 2 * SOUND_CONTROL_STEP + 30) {
        audio_adjust_volume(10);
        sound_message = "OUTPUT VOLUME UPDATED";
    } else if (x >= 3 * SOUND_CONTROL_STEP && x < 3 * SOUND_CONTROL_STEP + 65) {
        sound_message = audio_play_test() ? "TEST TONE COMPLETED" : "PLAYBACK UNAVAILABLE";
    } else if (x >= 5 * SOUND_CONTROL_STEP && x < 5 * SOUND_CONTROL_STEP + 65) {
        sound_show_peak = audio_test_input(&sound_input_peak);
        sound_message = sound_show_peak ? "INPUT PEAK" : "INPUT UNAVAILABLE";
    }
}

static void gui_draw_settings_window(gui_window_t *w)
{
    int x = w->x + SETTINGS_INSET;
    int y = w->y;
    int control = x + SETTINGS_CONTROL_X;
    int step = SETTINGS_OPTION_W + SETTINGS_OPTION_GAP;

    draw_text(x, y + 43, "APPEARANCE", WHITE, 1);
    draw_text(x, y + SETTINGS_WALLPAPER_Y + 8, "WALLPAPER", MUTED, 1);
    gui_settings_choice(control, y + SETTINGS_WALLPAPER_Y, 25, "<", 0);
    draw_text(control + 35, y + SETTINGS_WALLPAPER_Y + 8,
              wallpapers[desktop_wallpaper].name, WHITE, 1);
    gui_settings_choice(control + 144, y + SETTINGS_WALLPAPER_Y, 25, ">", 0);

    draw_text(x, y + SETTINGS_ACCENT_Y + 8, "ACCENT", MUTED, 1);
    for (unsigned i = 0; i < DESKTOP_ACCENTS; i++) {
        int left = control + (SETTINGS_SWATCH_W + SETTINGS_OPTION_GAP) * i;
        rectangle(left, y + SETTINGS_ACCENT_Y, SETTINGS_SWATCH_W, SETTINGS_OPTION_H,
                  PANEL_LIGHT);
        rectangle(left + 7, y + SETTINGS_ACCENT_Y + 5, SETTINGS_SWATCH_W - 14, 14,
                  desktop_accents[i]);
        if (i == desktop_accent)
            draw_outline(left, y + SETTINGS_ACCENT_Y, SETTINGS_SWATCH_W,
                         SETTINGS_OPTION_H, WHITE);
    }

    draw_text(x, y + SETTINGS_CLOCK_Y + 8, "CLOCK FORMAT", MUTED, 1);
    gui_settings_choice(control, y + SETTINGS_CLOCK_Y, SETTINGS_OPTION_W,
                        "24 HOUR", !clock_twelve_hour);
    gui_settings_choice(control + step, y + SETTINGS_CLOCK_Y, SETTINGS_OPTION_W,
                        "12 HOUR", clock_twelve_hour);

    int save_x = w->x + w->w - SETTINGS_INSET - SETTINGS_SAVE_WIDTH;
    int save_y = y + w->h - 33;
    gui_settings_choice(save_x, save_y, SETTINGS_SAVE_WIDTH, "SAVE TO DISK", 1);
    if (preferences_status)
        draw_text_limit(w->h < 215 ? control : x,
                        w->h < 215 ? y + 43 : save_y + 8, preferences_status,
                        CYAN, 1, (w->w - SETTINGS_SAVE_WIDTH - 3 * SETTINGS_INSET) / 6);

    if (w->h < 235)
        return;

    rectangle(x, y + 176, w->w - 2 * SETTINGS_INSET, 1, BORDER);
    draw_text(x, y + 188, "DISPLAY", MUTED, 1);
    char width[24], height[24];
    number_to_text(framebuffer_width(), width);
    number_to_text(framebuffer_height(), height);
    draw_text(control, y + 188, width, WHITE, 1);
    draw_text(control + 35, y + 188, "X", MUTED, 1);
    draw_text(control + 47, y + 188, height, WHITE, 1);
    if (vga_modes_available()) {
        gui_settings_choice(control + 90, y + 180, 52, "< MODE", 0);
        gui_settings_choice(control + 150, y + 180, 52, "MODE >", 0);
    } else {
        draw_text(control + 90, y + 188, "FIXED MODE", MUTED, 1);
    }
    if (w->w >= 600)
        draw_text_limit(control + 215, y + 188, vga_status(), MUTED, 1,
                        (w->w - 375) / 6);

    if (w->h >= 270) {
        draw_text(x, y + 221, "PROCESSOR", MUTED, 1);
        draw_text_limit(control, y + 221, cpu_name, WHITE, 1,
                        (w->w - 2 * SETTINGS_INSET - SETTINGS_CONTROL_X) / 6);
    }

    if (w->h >= 320) {
        char ram[24], uptime[16];
        number_to_text(system_ram_mb, ram);
        format_uptime(system_uptime, uptime);
        draw_text(x, y + 247, "USABLE RAM MIB", MUTED, 1);
        draw_text(control, y + 247, ram, WHITE, 1);
        draw_text(x, y + 273, "SYSTEM UPTIME", MUTED, 1);
        draw_text(control, y + 273, uptime, WHITE, 1);
    }
    if (w->h >= 405 && w->w >= 425)
        gui_draw_sound_settings(w);
}

static int gui_mode_direction;

static void gui_video_mode(int direction)
{
    /* Pointer pixels and drag snapshots are in the old framebuffer format. */
    gui_restore_mouse();
    if (!vga_cycle_mode(direction))
        return;

    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();
    int work_height = sh - GUI_TASKBAR_HEIGHT;
    gui_drag_bg_valid = 0;
    gui_dragging = 0;
    gui_start_menu_open = 0;
    mouse_set_bounds(sw, sh);
    gui_mouse_x = mouse_get_x();
    gui_mouse_y = mouse_get_y();

    for (int i = 0; i < GUI_APP_COUNT; i++) {
        gui_window_t *w = &gui_windows[i];
        if (!w->open)
            continue;
        w->old_w = gui_min(w->old_w, sw);
        w->old_h = gui_min(w->old_h, work_height);
        w->old_x = gui_min(gui_max(w->old_x, 0), sw - w->old_w);
        w->old_y = gui_min(gui_max(w->old_y, 0), work_height - w->old_h);
        w->w = w->maximized ? sw - 8 : gui_min(w->w, sw);
        w->h = w->maximized ? work_height - 66 : gui_min(w->h, work_height);
        w->x = w->maximized ? 4 : gui_min(gui_max(w->x, 0), sw - w->w);
        w->y = w->maximized ? 62 : gui_min(gui_max(w->y, 0), work_height - w->h);
    }
}

static void gui_settings_click(const gui_window_t *w, int x, int y)
{
    int save_x = w->w - SETTINGS_INSET - SETTINGS_SAVE_WIDTH;
    if (x >= save_x && x < save_x + SETTINGS_SAVE_WIDTH &&
        y >= w->h - 33 && y < w->h - 33 + SETTINGS_OPTION_H) {
        gui_save_preferences();
        return;
    }

    x -= SETTINGS_INSET + SETTINGS_CONTROL_X;
    if (x < 0)
        return;

    if (w->h >= 235 && vga_modes_available() && y >= 180 && y < 204) {
        if (x >= 90 && x < 142)
            gui_mode_direction = -1;
        else if (x >= 150 && x < 202)
            gui_mode_direction = 1;
        return;
    }

    if (w->h >= 405 && w->w >= 425 &&
        y >= SOUND_CONTROL_Y && y < SOUND_CONTROL_Y + SETTINGS_OPTION_H) {
        gui_sound_click(x);
        return;
    }

    if (y >= SETTINGS_ACCENT_Y && y < SETTINGS_ACCENT_Y + SETTINGS_OPTION_H) {
        unsigned index = x / (SETTINGS_SWATCH_W + SETTINGS_OPTION_GAP);
        if (index < DESKTOP_ACCENTS &&
            x % (SETTINGS_SWATCH_W + SETTINGS_OPTION_GAP) < SETTINGS_SWATCH_W) {
            desktop_accent = index;
            preferences_status = "UNSAVED CHANGES";
        }
        return;
    }

    if (y >= SETTINGS_WALLPAPER_Y && y < SETTINGS_WALLPAPER_Y + SETTINGS_OPTION_H) {
        if (x < 25 || (x >= 144 && x < 169)) {
            unsigned delta = x < 25 ? WALLPAPER_COUNT - 1 : 1;
            desktop_wallpaper = (desktop_wallpaper + delta) % WALLPAPER_COUNT;
            preferences_status = "UNSAVED CHANGES";
        }
        return;
    }

    int step = SETTINGS_OPTION_W + SETTINGS_OPTION_GAP;
    int option = x / step;
    if (option > 1 || x % step >= SETTINGS_OPTION_W)
        return;

    if (y >= SETTINGS_CLOCK_Y && y < SETTINGS_CLOCK_Y + SETTINGS_OPTION_H) {
        clock_twelve_hour = option == 1;
        preferences_status = "UNSAVED CHANGES";
    }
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


static int gui_browser_row_height(const gui_window_t *w)
{
    return gui_min(45, (w->h - BROWSER_LIST_Y - 30) / 5);
}

static void gui_draw_browser_chooser(const gui_window_t *w)
{
    int x = w->x + 18;
    int cell_width = (w->w - 44) / BROWSER_COLUMNS;
    int row_height = gui_browser_row_height(w);

    for (unsigned i = 0; i < packages_browser_count(); i++) {
        const packages_browser_info_t *browser = packages_browser_get(i);
        int left = x + (int)(i % BROWSER_COLUMNS) * (cell_width + 8);
        int top = w->y + BROWSER_LIST_Y + (int)(i / BROWSER_COLUMNS) * row_height;
        int selected = i == gui_selected_browser;
        rectangle(left, top, cell_width, row_height - 3, selected ? BG_BLUE : PANEL_LIGHT);
        if (selected)
            draw_outline(left, top, cell_width, row_height - 3, CYAN);
        draw_text_limit(left + 7, top + 4, browser->name, WHITE, 1,
                        row_height >= 25 ? (cell_width - 12) / 6 : (cell_width - 80) / 6);
        if (row_height >= 25)
            draw_text(left + 7, top + 15, browser->status, MUTED, 1);
        else
            draw_text(left + cell_width - 72, top + 4, browser->status, MUTED, 1);
    }

    const packages_browser_info_t *selected = packages_browser_get(gui_selected_browser);
    if (selected)
        draw_text_limit(x, w->y + w->h - 19, selected->detail, CYAN, 1, (w->w - 36) / 6);
}

static void gui_draw_app_manager_window(gui_window_t *w)
{
    int x = w->x + 18;
    int y = w->y + 48;

    int tab_y = w->y + BROWSER_TAB_Y;
    rectangle(x, tab_y, BROWSER_TAB_WIDTH, BROWSER_TAB_HEIGHT,
              gui_show_browsers ? PANEL_LIGHT : BG_BLUE);
    rectangle(x + BROWSER_TAB_WIDTH + 8, tab_y, BROWSER_TAB_WIDTH,
              BROWSER_TAB_HEIGHT, gui_show_browsers ? BG_BLUE : PANEL_LIGHT);
    draw_text(x + 9, y, "APPS", WHITE, 1);
    draw_text(x + BROWSER_TAB_WIDTH + 17, y, "BROWSERS", WHITE, 1);

    if (gui_show_browsers) {
        gui_draw_browser_chooser(w);
        return;
    }

    gui_app_manager_refresh();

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
            info.installed ? "REGISTERED" : "NO RECORD",
            info.installed ? GREEN : ORANGE,
            1, 10
        );

        int button_x = w->x + w->w - 94;

        rectangle(button_x, row_y + 5, 78, 24,
                  info.installed ? BG_BLUE : PANEL);

        draw_outline(button_x, row_y + 5, 78, 24,
                     info.installed ? ORANGE : CYAN);

        draw_text(
            button_x + (info.installed ? 16 : 8),
            row_y + 13,
            info.installed ? "REMOVE" : "ADD RECORD",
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

static void gui_draw_editor_status(const gui_window_t *w, size_t line, size_t column)
{
    int x = w->x + 24;
    int y = w->y + w->h - 35;
    char value[24];

    draw_text(x, y, "LN", MUTED, 1);
    number_to_text(line + 1, value);
    draw_text(x + 19, y, value, WHITE, 1);
    draw_text(x + 50, y, "COL", MUTED, 1);
    number_to_text(column + 1, value);
    draw_text(x + 76, y, value, WHITE, 1);
    draw_text(x + 104, y, "BYTES", MUTED, 1);
    number_to_text(dvted_len(&gui_editor), value);
    draw_text(x + 143, y, value, WHITE, 1);
    draw_text(x + 175, y, gui_editor.dirty ? "MODIFIED" : "CLEAN",
              gui_editor.dirty ? ORANGE : GREEN, 1);

    const char *message = gui_editor_status;
    if (!message)
        message = gui_editor_path_focus
            ? "EDIT PATH, THEN ENTER"
            : "TAB PATH  HOME/END LINE  DEL FORWARD";
    draw_text_limit(x, y + 15, message, MUTED, 1, (w->w - 48) / 6);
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
    int body_h = w->h - (body_y - w->y) - 43;

    rectangle(x, body_y, w->w - 32, body_h, BG);
    draw_outline(x, body_y, w->w - 32, body_h, BORDER);

    size_t rows = (size_t)gui_max(1, (body_h - 18) / 17);
    size_t columns = (size_t)gui_max(2, (w->w - 58) / 6);
    gui_editor_top = dvted_scroll_for_cursor(&gui_editor, gui_editor_top, rows);

    size_t line_count = dvted_line_count(&gui_editor);
    size_t cursor_line = 0;
    size_t cursor_col = 0;

    dvted_line_col(
        &gui_editor, &cursor_line, &cursor_col
    );

    if (cursor_col < gui_editor_left)
        gui_editor_left = cursor_col;
    else if (cursor_col - gui_editor_left >= columns)
        gui_editor_left = cursor_col - columns + 1;

    for (size_t row = 0; row < rows; row++) {
        size_t line_number = gui_editor_top + row;

        if (line_number >= line_count)
            break;

        size_t offset = dvted_line_offset(
            &gui_editor, line_number
        );

        if (offset == (size_t)-1)
            continue;

        size_t start = offset;
        for (size_t i = 0; i < gui_editor_left; i++) {
            char symbol = dvted_at(&gui_editor, start);
            if (!symbol || symbol == '\n')
                break;
            start++;
        }

        char line[256];
        size_t n = 0;
        if (start - offset < gui_editor_left)
            continue;

        while (n < columns && n + 1 < sizeof(line)) {
            char ch = dvted_at(&gui_editor, start + n);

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

        if (line_number == cursor_line && !gui_editor_path_focus) {
            int cursor_x = x + 9 + (int)(cursor_col - gui_editor_left) * 6;
            int cursor_y = body_y + 10 + (int)row * 17;

            draw_text(cursor_x, cursor_y, "_", CYAN, 1);
        }
    }

    gui_draw_editor_status(w, cursor_line, cursor_col);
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
    draw_outline(x, y, width, height, app == gui_active_app ? desktop_accents[desktop_accent] : BORDER);

    rectangle(x + 1, y + 1, width - 2,
              GUI_TITLE_HEIGHT, PANEL_LIGHT);

    draw_text_limit(x + 12, y + 11,
                    gui_app_names[app], WHITE, 1,
                    (width - 100) / 6);

    /* Minimize control */
    rectangle(x + width - 66, y + 7, 18, 16, BG_BLUE);
    rectangle(x + width - 62, y + 18, 10, 2, WHITE);

    /* Maximize control */
    rectangle(x + width - 43, y + 7, 18, 16, BG_BLUE);
    draw_outline(x + width - 39, y + 10, 10, 9, WHITE);

    /* Close control */
    rectangle(x + width - 20, y + 7, 14, 16, 0x633848);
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
    else if (app == 6)
        gui_draw_editor_window(w);
    else
        gui_draw_system_monitor(w);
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

    int sh = (int)framebuffer_height();

    /* Running application buttons. */
    int button_x = TASK_BUTTON_START;
    int button_width = task_button_width((int)framebuffer_width());

    for (int i = 0; i < GUI_APP_COUNT; i++) {
        if (!gui_windows[i].open)
            continue;

        rectangle(button_x, sh - 35, button_width, 28,
                  i == gui_active_app ? BG_BLUE : PANEL_LIGHT);

        draw_outline(button_x, sh - 35, button_width, 28,
                     i == gui_active_app ? desktop_accents[desktop_accent] : BORDER);

        draw_text_limit(button_x + 6, sh - 25,
                        gui_app_names[i], WHITE, 1, (button_width - 10) / 6);

        button_x += button_width + TASK_BUTTON_GAP;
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

static void gui_file_up(void)
{
    const char *current = gui_file_path();
    char parent[sizeof(gui_file_history[0])];
    unsigned slash = 1;
    for (unsigned i = 0; current[i]; i++) {
        parent[i] = current[i];
        if (i && current[i] == '/')
            slash = i;
    }
    parent[slash] = '\0';
    gui_file_visit(parent);
}

static void gui_file_open_selected(void)
{
    if (gui_file_selection >= gui_file_count)
        return;

    const vfs_directory_item_t *entry = &gui_file_items[gui_file_order[gui_file_selection]];
    const char *current = gui_file_path();
    char path[sizeof(gui_file_history[0])];
    unsigned end = 0;
    while (current[end]) {
        path[end] = current[end];
        end++;
    }
    unsigned length = 0;
    while (entry->name[length])
        length++;
    if (end + (end > 1) + length >= sizeof(path)) {
        gui_files_status = "PATH TOO LONG";
        return;
    }
    if (end > 1)
        path[end++] = '/';
    for (unsigned i = 0; i <= length; i++)
        path[end + i] = entry->name[i];

    if (entry->directory) {
        gui_file_visit(path);
        return;
    }
    if (gui_editor.dirty) {
        gui_files_status = "SAVE EDITOR CHANGES FIRST";
        return;
    }
    char content[256];
    uint32_t bytes;
    if (!vfs_read_file(path, content, sizeof(content), &bytes) ||
        dvted_load(&gui_editor, content, bytes) != 0) {
        gui_files_status = "CANNOT OPEN FILE";
        return;
    }
    for (unsigned i = 0; i <= end + length; i++)
        gui_editor_path[i] = path[i];
    gui_editor_path_focus = 0;
    gui_editor_top = 0;
    gui_editor_left = 0;
    gui_editor_replace_pending = 0;
    gui_editor_status = "FILE LOADED";
    gui_open_app(6);
}

static void gui_file_click(const gui_window_t *w, int x, int y)
{
    int rows = gui_file_rows(w);
    int columns = gui_file_columns(w);
    int page_size = rows * columns;
    int cell_width = (w->w - FILE_SIDEBAR - FILE_INSET) / columns;
    gui_files_status = 0;
    gui_file_refresh();

    gui_file_search_focused = y >= 39 && y < 60 &&
                              x >= gui_file_search_x(w) && x < w->w - FILE_INSET;
    if (gui_file_search_focused)
        return;

    if (y >= 39 && y < 60 && x >= FILE_INSET) {
        int tool = (x - FILE_INSET) / FILE_TOOL_STEP;
        if ((x - FILE_INSET) % FILE_TOOL_STEP >= FILE_TOOL_WIDTH)
            return;
        if (tool == 0)
            gui_file_step_history(-1);
        else if (tool == 1)
            gui_file_step_history(1);
        else if (tool == 2)
            gui_file_up();
    } else if (x >= FILE_INSET && x < FILE_SIDEBAR - 10 &&
               y >= FILE_LIST_TOP + 2 && y < w->h - FILE_FOOTER) {
        int row_height = (w->h - FILE_LIST_TOP - FILE_FOOTER - 4) / 5;
        switch ((y - FILE_LIST_TOP - 2) / row_height) {
            case 0: gui_file_visit("/"); return;
            case 1: gui_file_list_view = !gui_file_list_view; return;
            case 2: gui_file_show_hidden = !gui_file_show_hidden; break;
            case 3: gui_file_sort_descending = !gui_file_sort_descending; break;
            case 4: gui_file_folders_only = !gui_file_folders_only; break;
            default: return;
        }
        gui_file_reset_selection();
    } else if (y >= w->h - 29 && y < w->h - 9) {
        if (x >= 18 && x < 62 && gui_files_page)
            gui_file_selection = gui_files_page - page_size;
        else if (x >= 76 && x < 120 && gui_files_page + page_size < gui_file_count)
            gui_file_selection = gui_files_page + page_size;
    } else if (x >= FILE_SIDEBAR && x < FILE_SIDEBAR + cell_width * columns &&
               y >= FILE_LIST_TOP && y < FILE_LIST_TOP + rows * gui_file_row_height()) {
        unsigned index = gui_files_page + (y - FILE_LIST_TOP) / gui_file_row_height() * columns +
                         (x - FILE_SIDEBAR) / cell_width;
        if (index < gui_file_count) {
            gui_file_selection = index;
            gui_file_open_selected();
        }
    }
}

static int gui_file_handle_key(const gui_window_t *w, char key)
{
    if (key == '\t') {
        gui_file_search_focused = !gui_file_search_focused;
        return 1;
    }
    if (key == 27) {
        gui_file_search_focused = 0;
        gui_file_search[0] = '\0';
        gui_file_reset_selection();
        return 1;
    }
    if (gui_file_search_focused) {
        unsigned length = 0;
        while (gui_file_search[length])
            length++;
        if (key == '\n') {
            gui_file_search_focused = 0;
            return 1;
        }
        if (key == '\b' && length) {
            gui_file_search[length - 1] = '\0';
            gui_file_reset_selection();
        } else if (key >= 32 && key <= 126 && length + 1 < sizeof(gui_file_search)) {
            gui_file_search[length] = key;
            gui_file_search[length + 1] = '\0';
            gui_file_reset_selection();
        }
        return 1;
    }

    int step;
    int columns = gui_file_columns(w);
    int page_size = gui_file_rows(w) * columns;
    gui_file_refresh();
    switch (key) {
        case KEY_LEFT: step = -1; break;
        case KEY_RIGHT: step = 1; break;
        case KEY_UP: step = -columns; break;
        case KEY_DOWN: step = columns; break;
        case KEY_HOME: gui_file_selection = 0; return 1;
        case KEY_END: gui_file_selection = gui_file_count ? gui_file_count - 1 : 0; return 1;
        case KEY_PAGEUP: step = -page_size; break;
        case KEY_PAGEDOWN: step = page_size; break;
        case '\n': gui_file_open_selected(); return 1;
        case '\b': gui_file_up(); return 1;
        default: return 0;
    }

    if (gui_file_count) {
        int index = (int)gui_file_selection + step;
        gui_file_selection = gui_min(gui_max(index, 0), (int)gui_file_count - 1);
    }
    return 1;
}

static void gui_handle_click(int x, int y)
{
    int sw = (int)framebuffer_width();
    int sh = (int)framebuffer_height();

    int restart_confirmed = gui_restart_confirm;
    gui_restart_confirm = 0;

    /* Start button */
    if (y >= sh - GUI_TASKBAR_HEIGHT &&
        x >= 12 && x < 142) {
        gui_start_menu_open = !gui_start_menu_open;
        gui_redraw_needed = 1;
        return;
    }

    if (y >= sh - 35 && y < sh - 7 &&
        x >= FILES_PIN_X && x < FILES_PIN_X + FILES_PIN_WIDTH) {
        gui_start_menu_open = 0;
        gui_open_app(2);
        gui_redraw_needed = 1;
        return;
    }

    /* Start menu application selection */
    if (gui_start_menu_open) {
        int menu_x = 12;
        int menu_height = MENU_HEIGHT;
        int menu_y = sh - GUI_TASKBAR_HEIGHT - menu_height - 8;

        if (x >= menu_x && x < menu_x + MENU_WIDTH &&
            y >= menu_y && y < menu_y + menu_height) {

            int first_row = menu_y + MENU_FIRST_ROW;
            int row = (y - first_row) / MENU_ROW_HEIGHT;

            if (row == GUI_APP_COUNT && x >= menu_x + 10 &&
                x < menu_x + MENU_WIDTH - 10 &&
                y < first_row + (GUI_APP_COUNT + 1) * MENU_ROW_HEIGHT - 3) {
                if (!gui_editor.dirty) {
                    if (restart_confirmed) {
                        gui_start_menu_open = 0;
                        gui_open_app(0);
                        shell_reboot_guest();
                    } else {
                        gui_restart_confirm = 1;
                    }
                }
                gui_redraw_needed = 1;
                return;
            }

            if (y >= first_row &&
                row >= 0 && row < GUI_APP_COUNT) {
                gui_start_menu_open = 0;
                gui_open_app(row);
                gui_redraw_needed = 1;
                return;
            }

            gui_start_menu_open = 0;
            gui_redraw_needed = 1;
            return;
        }

        /* Clicking outside closes the menu */
        gui_start_menu_open = 0;
    }

    /* Desktop application icons */
    if (y >= 58 && y < 58 + 4 * 96 &&
        !gui_point_in_window(x, y)) {

        for (int i = 0; i < GUI_APP_COUNT; i++) {
            int column = i / 4;
            int row = i % 4;

            int left = 28 + column * 116;
            int top = 58 + row * 96;

            if (x >= left - 5 && x < left + 81 &&
                y >= top && y < top + 66) {
                gui_open_app(i);
                gui_redraw_needed = 1;
                return;
            }
        }
    }

    /* Taskbar application buttons */
    if (y >= sh - GUI_TASKBAR_HEIGHT) {
        int bx = TASK_BUTTON_START;
        int button_width = task_button_width(sw);

        for (int i = 0; i < GUI_APP_COUNT; i++) {
            if (!gui_windows[i].open)
                continue;

            if (x >= bx && x < bx + button_width) {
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

            bx += button_width + TASK_BUTTON_GAP;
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

    if (app == 2 && y >= w->y + GUI_TITLE_HEIGHT) {
        gui_file_click(w, x - w->x, y - w->y);
        gui_redraw_needed = 1;
        return;
    }

    if (app == 3 && y >= w->y + GUI_TITLE_HEIGHT) {
        gui_settings_click(w, x - w->x, y - w->y);
        gui_redraw_needed = !gui_mode_direction;
        return;
    }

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
            gui_editor_path_focus = 1;
            gui_editor_replace_pending = 0;
            gui_editor_status = 0;
            gui_redraw_needed = 1;
            return;
        }

        if (y >= path_y && y < path_y + 27 &&
            x >= button_x && x < button_x + 58) {
            if (gui_editor.dirty && !gui_editor_replace_pending) {
                gui_editor_replace_pending = 1;
                gui_editor_status = "UNSAVED CHANGES - CLICK LOAD AGAIN TO DISCARD";
                gui_redraw_needed = 1;
                return;
            }

            gui_editor_replace_pending = 0;
            char content[256];
            uint32_t length = 0;
            if (vfs_read_file(gui_editor_path, content, sizeof(content), &length) &&
                dvted_load(&gui_editor, content, length) == 0) {
                gui_editor_top = 0;
                gui_editor_left = 0;
                gui_editor_status = "FILE LOADED";
            } else {
                gui_editor_status = "LOAD FAILED - CHECK FILE PATH";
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

            gui_editor_replace_pending = 0;
            if (length != (size_t)-1 && vfs_write_file(gui_editor_path, content)) {
                dvted_mark_clean(&gui_editor);
                gui_editor_status = "FILE SAVED TO DISK";
            } else {
                gui_editor_status = "SAVE FAILED - CHECK PATH OR STORAGE";
            }

            gui_editor_path_focus = 0;
            gui_redraw_needed = 1;
            return;
        }

        gui_editor_path_focus = 0;
        gui_editor_replace_pending = 0;
        gui_redraw_needed = 1;
    }


    if (app == 4 && y >= w->y + GUI_TITLE_HEIGHT) {
        gui_app_search_focus = 0;

        int left = x - w->x - 18;
        int top = y - w->y;

        if (top >= BROWSER_TAB_Y && top < BROWSER_TAB_Y + BROWSER_TAB_HEIGHT &&
            left >= 0 && left < 2 * BROWSER_TAB_WIDTH + 8 &&
            (left < BROWSER_TAB_WIDTH || left >= BROWSER_TAB_WIDTH + 8)) {
            gui_show_browsers = left >= BROWSER_TAB_WIDTH + 8;
            gui_redraw_needed = 1;
            return;
        }

        if (gui_show_browsers) {
            int cell_width = (w->w - 44) / BROWSER_COLUMNS;
            int row_height = gui_browser_row_height(w);
            if (left >= 0 && left < w->w - 36 && top >= BROWSER_LIST_Y &&
                top < BROWSER_LIST_Y + 5 * row_height &&
                left % (cell_width + 8) < cell_width &&
                (top - BROWSER_LIST_Y) % row_height < row_height - 3) {
                unsigned index = (top - BROWSER_LIST_Y) / row_height * BROWSER_COLUMNS +
                                 left / (cell_width + 8);
                if (packages_browser_get(index)) {
                    gui_selected_browser = index;
                    gui_redraw_needed = 1;
                }
            }
            return;
        }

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

    if (gui_mode_direction) {
        gui_video_mode(gui_mode_direction);
        gui_mode_direction = 0;
        gui_draw();
    }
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
    if (gui_active_app == 2 && gui_windows[2].open && !gui_windows[2].minimized) {
        if (!gui_file_handle_key(&gui_windows[2], key))
            return 0;
        gui_draw();
        return 1;
    }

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

    gui_editor_replace_pending = 0;
    gui_editor_status = 0;
    if (key == '\t' || key == 27) {
        gui_editor_path_focus = key == '\t' && !gui_editor_path_focus;
        gui_draw();
        return 1;
    }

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
    } else if (key == KEY_LEFT) {
        dvted_left(&gui_editor);
    } else if (key == KEY_RIGHT) {
        dvted_right(&gui_editor);
    } else if (key == KEY_HOME) {
        dvted_home(&gui_editor);
    } else if (key == KEY_END) {
        dvted_end(&gui_editor);
    } else if (key == KEY_DELETE) {
        dvted_delete(&gui_editor);
    } else if (key == KEY_PAGEUP) {
        for (int i = 0; i < 8; i++)
            dvted_up(&gui_editor);
    } else if (key == KEY_PAGEDOWN) {
        for (int i = 0; i < 8; i++)
            dvted_down(&gui_editor);
    } else if (key == '\b') {
        dvted_backspace(&gui_editor);
    } else if (key == '\n' || (key >= 32 && key <= 126)) {
        if (dvted_insert(&gui_editor, key) == -1)
            gui_editor_status = "DOCUMENT FULL - 255 BYTE LIMIT";
    } else {
        return 0;
    }

    gui_draw();
    return 1;
}

