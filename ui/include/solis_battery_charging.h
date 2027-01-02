#pragma once

/*
 * The charging screen: when the cable goes in, the level in a green ring for a
 * moment, as on an iPhone. solis_battery shows it. A touch or a button press
 * closes it early. On a dark screen it fades in dimly, then back to black.
 */

#include <stdbool.h>

#define SOLIS_BATTERY_CHARGING_MS 3000
#define SOLIS_BATTERY_CHARGING_FADE_MS 200 /* in and out, on a lit screen */
#define SOLIS_BATTERY_CHARGING_DIM 60 /* percent of full, to the eye */

/* The cable went in: the charging sound, and the screen once it's over, so that
 * drawing never disturbs it. Without the sound (muted, turned off, or Do Not
 * Disturb), the screen at once. On a dark screen, Do Not Disturb has neither. */
void solis_battery_charging_begin(int percent);
void solis_battery_charging_show(int percent);
/* Also when it's still to come. */
void solis_battery_charging_close(void);
bool solis_battery_charging_visible(void);
