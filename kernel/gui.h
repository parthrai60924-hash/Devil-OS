
#ifndef DEVIL_GUI_H
#define DEVIL_GUI_H

#include <stdint.h>

void gui_init(void);
void gui_load_preferences(void);
void gui_draw(void);
void gui_update_clock(void);
void gui_update_dynamic(void);
void gui_set_clock(const char *time_text, const char *date_text);

void gui_set_system_info(const char *cpu,
                         uint64_t ram_mb,
                         uint64_t ticks,
                         uint64_t uptime_seconds);

void gui_console_clear(void);
void gui_console_add_line(const char *line);
void gui_console_set_input(const char *input);
void gui_console_scroll(int lines);


void gui_handle_mouse(int x, int y, uint8_t buttons);
int gui_accepts_keyboard(void);
int gui_app_manager_accepts_keyboard(void);
void gui_app_manager_handle_key(char key);
int gui_handle_key(char key);

void gui_enable_native_battery(void);
void gui_refresh_native_battery(void);

#endif

