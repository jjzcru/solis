#pragma once

/* Shared between the launcher's files; not for apps. */

#include "solis_launcher.h"
#include "solis_settings.h"

/* Brookesia's dark style, and a light one. */
#define LAUNCHER_BG_COLOR (solis_settings_light() ? 0xF2F2F7 : 0x1A1A1A)
#define LAUNCHER_BAR_COLOR (solis_settings_light() ? 0xDCDCE0 : 0x38393A)
#define LAUNCHER_TEXT_COLOR (solis_settings_light() ? 0x000000 : 0xFFFFFF)
#define LAUNCHER_SUBTLE_COLOR (solis_settings_light() ? 0x6C6C70 : 0xC6C6C6)

/* A running app. */
typedef struct {
    const solis_app_t *app;
    lv_obj_t *screen;
    lv_draw_buf_t
        *snapshot; /* taken when it last went to the background; may be NULL */
} launcher_task_t;

/* Running apps, most recently used first. */
size_t launcher_task_count(void);
const launcher_task_t *launcher_task(size_t index);

lv_obj_t *launcher_screen_create(uint32_t bg_color, uint32_t text_color);

/* launcher_home.c: built once, kept for the launcher's lifetime. */
lv_obj_t *launcher_home_create(void);
void launcher_home_refresh_status(void);

/* launcher_recents.c: built each time recents is shown, deleted on leaving. */
lv_obj_t *launcher_recents_create(void);

/* launcher_gesture.c: edge gesture areas on the top layer. */
void launcher_gesture_create(void);
void launcher_gesture_set_back_enabled(bool enabled);
void launcher_gesture_delete(void);
