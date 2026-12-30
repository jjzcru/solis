#pragma once

/*
 * System settings: what the Settings app changes, saved in the store under the
 * "settings" namespace and applied at startup (solis_ui_init calls
 * solis_settings_apply). Any app may read them.
 *
 *   brightness   1..100 percent          "settings"/"brightness"
 *   time zone    a POSIX TZ string       "settings"/"tz"
 */

#include <stdbool.h>
#include <stddef.h>

#define SOLIS_SETTINGS_NS "settings"
#define SOLIS_SETTINGS_DEFAULT_BRIGHTNESS 70

typedef struct {
    const char *posix; /* POSIX TZ string, what the C library uses */
    const char *name;  /* shown in Settings */
} solis_time_zone_t;

/* The time zones Settings offers: Brookesia's list, plus a few. */
extern const solis_time_zone_t solis_time_zones[];
extern const size_t solis_time_zone_count;

/* Loads the saved settings and applies them to the platform. */
void solis_settings_apply(void);

int solis_settings_brightness(void);
/* Applies at once; `save` also stores it. A slider applies while dragging and
 * saves on release, to spare the flash. */
void solis_settings_set_brightness(int percent, bool save);

/* Index into solis_time_zones; the first (UTC) if the saved one isn't listed. */
size_t solis_settings_time_zone(void);
void solis_settings_set_time_zone(size_t index);
