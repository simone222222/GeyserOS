#ifndef GEYSEROS_APPS_H
#define GEYSEROS_APPS_H

#include <wm.h>

/* Launchers (focus existing or spawn new window) */
wm_window_t *app_notepad_open(const char *filepath);
wm_window_t *app_paint_open(const char *filepath);
wm_window_t *app_explorer_open(const char *dirpath);
wm_window_t *app_settings_open(void);
wm_window_t *app_log_open(void);
wm_window_t *app_terminal_open(void);

void app_launch_by_id(app_id_t id);

#endif /* GEYSEROS_APPS_H */
