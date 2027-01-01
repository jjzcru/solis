#pragma once

/* Controls for the simulator's stand-ins, for tests. Not part of solis_platform.h. */

#include "solis_platform.h"

/* Makes solis_platform_motion report `motion` instead of following the
 * keyboard. NULL goes back to the keyboard. */
void sim_motion_override(const solis_motion_t *motion);

/* Where solis_store.h keeps its values: loads `path` and saves every change to
 * it. NULL keeps everything in memory (the default, used by tests) and clears it. */
void sim_store_open(const char *path);

/* Sound: how many sounds have played, and the volume they'd play at. The
 * simulator also plays them through the computer's speakers when it has a window. */
int sim_sounds_played(void);
solis_sound_t sim_last_sound(void);
int sim_volume(void);

/* Whether the UI last turned the screen's light on (solis_platform_set_screen_on). */
bool sim_screen_on(void);

/* Whether the UI asked for the power to be cut (solis_platform_power_off). */
bool sim_powered_off(void);

/* The brightness the UI last asked for, in percent. */
int sim_brightness(void);

/* The battery: its level (-1 for none), whether the cable is in, and whether
 * it's charging. It starts at 80%, unplugged. */
void sim_battery(int percent, bool plugged, bool charging);
/* Reads the C key and moves the charge along; the window's loop calls it. */
void sim_battery_poll(void);

/* The clock: moved this many seconds ahead of the computer's, and whether it
 * has been set (solis_platform_clock). */
void sim_clock(int64_t ahead_s, bool set);

/* Whether the UI has the clock set from the internet. */
bool sim_time_auto(void);
/* What looking up the time zone finds: NULL for a failure. Without this, it's
 * the computer's own. And how many lookups there have been. */
void sim_time_zone(const char *city);
int sim_time_zone_lookups(void);

/* Wi-Fi: false is every router being off. A connection is lost and its rejoin
 * fails, and so do new joins, until it's true again. */
void sim_wifi_routers(bool on);
/* One of them going out of range and back, and its signal in dBm. */
void sim_wifi_network(const char *ssid, bool in_range);
void sim_wifi_signal(const char *ssid, int rssi);
/* Its password changing, so that it refuses the saved one; and its name. */
void sim_wifi_refuse(const char *ssid, bool refuse);
void sim_wifi_rename(const char *ssid, const char *name);

/* What a check for updates finds from now on: NULL for nothing new. And whether
 * checking and installing fail. Then how many checks there have been, how many
 * times a version was kept, and how many restarts were asked for. */
void sim_update(const char *version, bool from_mac);
void sim_update_fails(bool fails);
int sim_update_checks(void);
int sim_update_kept(void);
int sim_restarts(void);

/* The setup page without a socket: runs one request through the same routes
 * the simulator's server at http://localhost:8080 uses, and returns the reply's
 * status; `body` (may be NULL) gets the reply's body. */
#include "solis_portal.h"
int sim_portal_request(const char *method, const char *path,
                       const char *request_body, char *body, size_t size);
