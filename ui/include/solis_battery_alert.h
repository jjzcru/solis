#pragma once

/*
 * The low battery alert, as on an iPhone: a full-screen message saying how much
 * is left, which offers Low Power Mode. It goes over whatever is showing and
 * lights the screen. solis_battery shows it, and takes it away when the charger
 * goes in.
 */

#include <stdbool.h>

/* If the screen was off, it goes off again after this long without a touch,
 * even with Auto-lock at "Never": nobody may be looking. */
#define SOLIS_BATTERY_ALERT_LIT_MS 15000

/* Shows it, or updates the one showing. In Do Not Disturb a dark screen stays
 * dark, and it's there once the screen is turned on. */
void solis_battery_alert_show(int percent);
void solis_battery_alert_close(void);
bool solis_battery_alert_visible(void);
