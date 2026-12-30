#pragma once

#include "lvgl.h"

/* The panel is 466x466 and round, so the corners are not visible. */
#define SOLIS_SCREEN_SIZE 466

/* Builds the UI on the active screen. Call once, with the LVGL lock held. */
void solis_ui_init(void);

/* Undoes solis_ui_init: deletes every screen, object and timer the UI created.
 * The simulator's hot reload calls it before unloading the UI's code. */
void solis_ui_deinit(void);
