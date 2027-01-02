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
 * It fades out, and in again more quickly. From the start of the fade out it
 * counts as off: a touch then wakes it, like any other.
 *
 * Started and stopped by solis_ui_init / solis_ui_deinit.
 */

#include <stdbool.h>
#include <stdint.h>

#define SOLIS_SCREEN_FADE_OUT_MS 500
#define SOLIS_SCREEN_FADE_IN_MS 300
#define SOLIS_SCREEN_FADE_GLANCE_MS 500 /* in to a dim glance, and up from it */

void solis_screen_start(void);
void solis_screen_stop(void);

bool solis_screen_is_on(void);
void solis_screen_set_on(bool on);
/* Turns a dark screen on by itself, for something worth showing: it goes off
 * again after `ms` unless it's touched or a button is pressed, even with the
 * timeout at never. It fades in to `percent` of full, as the eye sees it: under
 * 100 it's a glance, and a touch, a button or raising the watch then fades it up
 * the rest of the way. Does nothing if it's on already, or in Do Not Disturb. */
void solis_screen_light_up(uint32_t ms, int percent);
/* Wakes it fully if it lit up by itself. False if it hadn't. */
bool solis_screen_wake_fully(void);
