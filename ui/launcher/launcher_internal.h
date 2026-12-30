#pragma once

/* Shared between the launcher's files; not for apps. */

#include "solis_launcher.h"

#define LAUNCHER_BG_COLOR 0x1A1A1A  /* Brookesia dark: display background */
#define LAUNCHER_BAR_COLOR 0x38393A /* Brookesia dark: status bar */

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

/* A screen with the launcher's background. */
lv_obj_t *launcher_screen_create(uint32_t bg_color);

/* launcher_home.c: built once, kept for the launcher's lifetime. */
lv_obj_t *launcher_home_create(void);
void launcher_home_refresh_status(void);

/* launcher_recents.c: built each time recents is shown, deleted on leaving. */
lv_obj_t *launcher_recents_create(void);

/* launcher_gesture.c: edge gesture areas on the top layer. */
void launcher_gesture_create(void);
void launcher_gesture_set_back_enabled(bool enabled);
void launcher_gesture_delete(void);
