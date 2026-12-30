#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"
#include "solis_icons.h" /* generated: SOLIS_ICON_* and the solis_icons_<size> fonts */
#include "solis_ui.h" /* solis_button_t, solis_press_t */

/*
 * An app is this struct and nothing else: each app file exports exactly one
 * solis_app_t and keeps everything else static. Register it in ui/apps/apps.c.
 *
 * Lifecycle, as in ESP-Brookesia: an app keeps running in the background after
 * you go home, until it's closed from the recents screen (or the launcher needs
 * room for another app).
 *
 *   create ──▶ [running] ──pause──▶ [background] ──resume──▶ [running]
 *                    └──────────────── destroy (closed) ◀──────────┘
 */
typedef struct solis_app {
    const char *
        id; /* stable and lowercase, e.g. "counter"; later the storage namespace */
    const char *name; /* shown under the icon */
    const char *
        icon; /* a SOLIS_ICON_* name: any Phosphor icon, e.g. SOLIS_ICON_TIMER or SOLIS_ICON_HEART_FILL */
    uint32_t color; /* icon colour, 0xRRGGBB */

    /* Build the app's UI on `screen` (black, not scrollable). The screen is kept
     * while the app is in the background. Keep the bottom ~40 px and the left
     * ~28 px free of controls: those edges are for navigation gestures. */
    void (*create)(lv_obj_t *screen);

    /* Closed: undo everything create did that LVGL won't (delete lv_timers,
     * free memory, save state). The launcher deletes the screen afterwards.
     * May be NULL. */
    void (*destroy)(void);

    /* Optional. Called when the app goes to the background (home or recents),
     * and when it comes back. Stop and restart anything that shouldn't run
     * unseen, such as fast timers or sensors. */
    void (*pause)(void);
    void (*resume)(void);

    /* Optional. The back gesture: return true if the app handled it (for
     * example by closing its own sub-page). Returning false, or leaving this
     * NULL, goes home. */
    bool (*back)(void);

    /* Optional. A hardware button: return true if the app used it. Returning
     * false, or leaving this NULL, lets the launcher handle it (a click goes
     * home, a double click opens recents). */
    bool (*button)(solis_button_t button, solis_press_t press);
} solis_app_t;

/* The registry, in launcher order. Defined in ui/apps/apps.c. */
extern const solis_app_t *const solis_apps[];
extern const size_t solis_app_count;
