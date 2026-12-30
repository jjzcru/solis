#pragma once

#include "solis_app.h"

/*
 * A launcher modelled on ESP-Brookesia's Phone system, adapted to a round screen:
 *
 * - Home: a status bar (Wi-Fi, clock, battery) over pages of app icons, 2 x 2
 *   per page, swiped left and right, with page dots at the bottom.
 * - Gestures, from the screen edges:
 *     swipe up from the bottom edge, quickly    → home
 *     swipe up from the bottom edge and hold    → recents
 *     swipe right from the left edge            → back
 *   A bar at the bottom edge grows as you swipe up.
 * - Recents: a card per running app with a snapshot of its screen. Swipe a card
 *   sideways to browse, up to close the app; tap to open it; the trash button
 *   closes them all.
 */

/* At most this many apps run at once; opening another closes the least recent. */
#define SOLIS_LAUNCHER_MAX_RUNNING 4

/* Builds the launcher and shows home. Call once, with the LVGL lock held. */
void solis_launcher_start(void);

/* Undoes start: closes every app and deletes everything the launcher created,
 * leaving a blank screen. solis_launcher_start can then run again. */
void solis_launcher_stop(void);

/* Opens `app`, or brings it back if it's already running. */
void solis_launcher_open(const solis_app_t *app);

/* Shows home. Any open app keeps running in the background. */
void solis_launcher_home(void);

/* Shows the recents screen. Does nothing if no app is running. */
void solis_launcher_recents(void);

/* The back gesture: asks the open app first, then goes home. */
void solis_launcher_back(void);

/* A hardware button: the open app first, then a click goes home and a double
 * click opens recents. */
void solis_launcher_button(solis_button_t button, solis_press_t press);

/* Closes a running app: calls its destroy and deletes its screen. */
void solis_launcher_close(const solis_app_t *app);

/* Closes every running app. */
void solis_launcher_close_all(void);

/* The app on screen, or NULL on home or recents. */
const solis_app_t *solis_launcher_current(void);

bool solis_launcher_is_running(const solis_app_t *app);
bool solis_launcher_recents_visible(void);
