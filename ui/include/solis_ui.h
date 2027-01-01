#pragma once

#include "lvgl.h"

/* The panel is 466x466 and round, so the corners are not visible. */
#define SOLIS_SCREEN_SIZE 466

/* Builds the UI on the active screen. Call once, with the LVGL lock held. */
void solis_ui_init(void);

/* Hardware buttons. BOOT is the side button on GPIO0. PWR is the power button,
 * read through the AXP2101 power chip: clicks only (holding it for several
 * seconds powers the board off, in the chip itself). */
typedef enum {
    SOLIS_BUTTON_BOOT,
    SOLIS_BUTTON_PWR,
} solis_button_t;

/* A click and a double click never both happen: a click is reported once it's
 * clear no second press is coming. A long press is reported while still held. */
typedef enum {
    SOLIS_PRESS_CLICK,
    SOLIS_PRESS_DOUBLE,
    SOLIS_PRESS_LONG,
} solis_press_t;

/* A hardware button was pressed. Call with the LVGL lock held.
 *   - A PWR click turns the screen off and on, like a phone's side button.
 *     Holding it shows the power off screen (solis_power_off.h).
 *     Apps never see PWR.
 *   - While the screen is off, a BOOT press only turns it on.
 *   - Otherwise BOOT goes to the open app first (solis_app_t.button); if the app
 *     doesn't take it, a click goes home and a double click opens recents. */
void solis_ui_button(solis_button_t button, solis_press_t press);

/* Undoes solis_ui_init: deletes every screen, object and timer the UI created.
 * The simulator's hot reload calls it before unloading the UI's code. */
void solis_ui_deinit(void);
