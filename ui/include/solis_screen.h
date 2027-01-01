#pragma once

/*
 * The screen turning off and on, like locking a phone: the light goes off and
 * the UI stops drawing, but everything else keeps running (apps, Wi-Fi, the
 * clock), and waking shows exactly what was there.
 *
 *   off   a PWR click, or no touch or button press for the screen timeout
 *         (solis_settings_screen_timeout_now)
 *   on    a PWR click, a BOOT press, a tap (solis_settings_tap_to_wake), or
 *         raising the watch to look at it (solis_settings_raise_to_wake). The waking press or tap only wakes:
 *         it doesn't reach the app underneath.
 *
 * Started and stopped by solis_ui_init / solis_ui_deinit.
 */

#include <stdbool.h>

void solis_screen_start(void);
void solis_screen_stop(void);

bool solis_screen_is_on(void);
void solis_screen_set_on(bool on);
