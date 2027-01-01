#pragma once

/*
 * System settings: what the Settings app changes, saved in the store under the
 * "settings" namespace and applied at startup (solis_ui_init calls
 * solis_settings_apply). Any app may read them.
 *
 *   brightness   1..100 percent          "settings"/"brightness"
 *   time zone    a POSIX TZ string       "settings"/"tz"
 *                and its city, if chosen by city or found   "settings"/"tz_city"
 *   find it      0 or 1                  "settings"/"tz_auto"
 *   set clock    0 or 1                  "settings"/"time_auto"
 *   24-hour      0 or 1                  "settings"/"h24"
 *   screen off   seconds, 0 never        "settings"/"timeout"
 *   raise wakes  0 or 1                  "settings"/"raise"
 *   tap wakes    0 or 1                  "settings"/"tap"
 *   battery %    0 or 1                  "settings"/"batt_pct"
 *   low power    0 or 1                  "settings"/"low_power"
 *   volume       0..100 percent          "settings"/"volume"
 *   muted        0 or 1                  "settings"/"mute"
 *   Wi-Fi on     0 or 1                  "settings"/"wifi_on"
 *   network      the one saved network   "settings"/"wifi_ssid", "settings"/"wifi_pass"
 */

#include <stdbool.h>
#include <stddef.h>

#include "solis_platform.h"

#define SOLIS_SETTINGS_NS "settings"
#define SOLIS_SETTINGS_DEFAULT_BRIGHTNESS 70
#define SOLIS_SETTINGS_DEFAULT_VOLUME 60
#define SOLIS_SETTINGS_DEFAULT_SCREEN_TIMEOUT 30 /* seconds, as on an iPhone */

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

/* How long without a touch or a button press before the screen turns off, in
 * seconds; 0 is never. One of solis_screen_timeouts. */
extern const int solis_screen_timeouts[];
extern const size_t solis_screen_timeout_count;
int solis_settings_screen_timeout(void);
void solis_settings_set_screen_timeout(int seconds);

/* Raise to wake: lifting the watch to look at it turns the screen on. On by
 * default, as on an iPhone or Apple Watch. */
bool solis_settings_raise_to_wake(void);
void solis_settings_set_raise_to_wake(bool on);

/* Tap to wake: touching the dark screen turns it on. On by default. Off, a
 * touch on the dark screen does nothing (and still never reaches the app). */
bool solis_settings_tap_to_wake(void);
void solis_settings_set_tap_to_wake(bool on);

/* Battery percentage: home's status bar shows the level as a number in the
 * battery. Off by default. */
bool solis_settings_battery_percentage(void);
void solis_settings_set_battery_percentage(bool on);

/* Low Power Mode, as on an iPhone: the screen at half the chosen brightness and
 * off after SOLIS_LOW_POWER_TIMEOUT seconds, and a yellow battery in the status
 * bar. The choices themselves are kept, to come back to. solis_battery turns it
 * off once the watch has charged to SOLIS_LOW_POWER_END percent. */
#define SOLIS_LOW_POWER_TIMEOUT 15
#define SOLIS_LOW_POWER_END 80
bool solis_settings_low_power(void);
void solis_settings_set_low_power(bool on);
/* The screen timeout in force: the chosen one, or Low Power Mode's. */
int solis_settings_screen_timeout_now(void);

/* The brightness in force: the chosen one, or Low Power Mode's half of it. */
int solis_settings_brightness_now(void);

/* Sound. Like brightness, volume applies at once and saves when asked; muting
 * keeps the volume, to come back to. */
int solis_settings_volume(void);
void solis_settings_set_volume(int percent, bool save);
bool solis_settings_muted(void);
void solis_settings_set_muted(bool muted);

/* The time zone: one of solis_time_zones, or any city (solis_cities.h). */
/* Index into solis_time_zones; solis_time_zone_count if it's a city. */
size_t solis_settings_time_zone(void);
void solis_settings_set_time_zone(size_t index);
/* The city, as in solis_cities.h ("America/New_York"); "" if it's not one. */
const char *solis_settings_city(void);
/* False if there's no such city; then nothing changes. */
bool solis_settings_set_city(const char *name);
/* To show: "US Eastern", or the city, "New York". Good until the next call. */
const char *solis_settings_time_zone_name(void);

/* Setting the time zone automatically: each time Wi-Fi connects, and once a day
 * while it stays so, a server is asked where the watch's internet address is
 * (solis_platform_time_zone_find). Off by default, as that server sees the
 * address. A failure is tried again after a minute, then less and less often. */
typedef enum {
    SOLIS_ZONE_MANUAL,
    SOLIS_ZONE_NO_WIFI,
    SOLIS_ZONE_FINDING,
    SOLIS_ZONE_SET,
    SOLIS_ZONE_FAILED, /* will be tried again */
} solis_zone_state_t;
#define SOLIS_ZONE_RETRY_MIN_MS (60 * 1000)
#define SOLIS_ZONE_RETRY_MAX_MS (60 * 60 * 1000)
#define SOLIS_ZONE_AGAIN_MS (24 * 60 * 60 * 1000)
bool solis_settings_time_zone_auto(void);
void solis_settings_set_time_zone_auto(bool on);
solis_zone_state_t solis_settings_time_zone_state(void);

/* Setting the clock automatically, from the internet. On by default. */
bool solis_settings_time_auto(void);
void solis_settings_set_time_auto(bool on);

/* 24-hour time. On by default; off is "9:41 PM". */
bool solis_settings_24_hour(void);
void solis_settings_set_24_hour(bool on);
/* A time as the user wants it: "21:41", or "9:41 PM" ("9:41" without `suffix`,
 * as in an iPhone's status bar). Returns `out`. */
const char *solis_settings_format_time(int hour, int minute, bool suffix,
                                       char *out, size_t size);

/* Wi-Fi. Turning it on (here or at startup) rejoins the saved network. When a
 * join fails or a lost connection doesn't come back (the router is off or
 * restarting), the saved network is tried again after SOLIS_WIFI_RETRY_MIN_MS,
 * then after twice as long each time, up to SOLIS_WIFI_RETRY_MAX_MS, until it
 * connects. Not after Disconnect, nor while the setup hotspot is open. */
#define SOLIS_WIFI_RETRY_MIN_MS 15000
#define SOLIS_WIFI_RETRY_MAX_MS (2 * 60 * 1000)

bool solis_settings_wifi_enabled(void);
void solis_settings_set_wifi_enabled(bool on);
/* The saved network's name; false if none. */
bool solis_settings_wifi_saved(char *ssid, size_t size);
/* Joins a network. `password` NULL reuses the saved one if it's the same
 * network. Like Brookesia, the network is saved only once the join succeeds,
 * replacing the previous one; a failed join leaves the saved one as it was. */
void solis_settings_wifi_join(const char *ssid, const char *password);
/* Erases the saved network, and disconnects if it's the one in use. */
void solis_settings_wifi_forget(void);

/* Wi-Fi setup from a phone (the setup hotspot; see solis_platform_portal_*).
 * Starting turns Wi-Fi on. A network submitted from the phone goes through
 * solis_settings_wifi_join, so it's saved only if joining it works. The
 * hotspot closes SOLIS_PORTAL_LINGER_MS after a successful join (the phone's
 * page shows the result meanwhile), after SOLIS_PORTAL_IDLE_MS without a
 * submission, or with solis_settings_portal_stop. */
#define SOLIS_PORTAL_LINGER_MS 5000
#define SOLIS_PORTAL_IDLE_MS (5 * 60 * 1000)

bool solis_settings_portal_start(void);
void solis_settings_portal_stop(void);
/* The running hotspot, or NULL. */
const solis_portal_t *solis_settings_portal(void);
/* The last network submitted from the phone ("" if none yet). */
const char *solis_settings_portal_joining(void);

/* Stops what solis_settings_apply started, for solis_ui_deinit. */
void solis_settings_stop(void);
