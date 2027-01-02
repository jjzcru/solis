#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "solis_update_info.h"

/*
 * Everything the UI needs from the hardware goes through here.
 * firmware/ implements it with the real device, simulator/ with stand-ins.
 */

/* Short name of where the UI is running, shown on screen. */
const char *solis_platform_name(void);

/* What the status bar shows. */
typedef struct {
    bool time_valid;     /* false until the clock has been set */
    int hour;            /* local time, 0..23 */
    int minute;          /* 0..59 */
    int battery_percent; /* 0..100, or -1 if unknown (the icon is hidden) */
    bool charging;       /* only ever true while plugged */
    bool plugged;   /* the USB cable is giving power; a full battery is plugged
                      but not charging */
    int wifi_level; /* -1 hidden, 0 disconnected, 1..3 signal bars */
} solis_status_t;

void solis_platform_status(solis_status_t *out);

/* The time, in seconds since 1970 (UTC), for dating what's saved. False until
 * the clock has been set. */
bool solis_platform_clock(int64_t *epoch);

/* The exact build, from `git describe` (e.g. "0.1.0-3-g27efee1"). The release's
 * version is SOLIS_VERSION, from solis.json. */
const char *solis_platform_version(void);

/* Screen brightness, 1..100 percent. On the board it sets the panel; in the
 * simulator it dims the window. */
void solis_platform_set_brightness(int percent);

/* Turns the screen's light off (false) or back on at the brightness last set.
 * The UI stops drawing while it's off (solis_screen.h); everything else keeps
 * running. Board: the panel's brightness to 0, which turns the AMOLED's light
 * off, a slower processor, and Wi-Fi that stays joined but listens less often.
 * Simulator: nothing to do, the UI draws the black itself. */
void solis_platform_set_screen_on(bool on);

/* Cuts the power. On the board it goes within moments; if this returns and the
 * UI is still running a while later, it couldn't. In the simulator the window
 * closes. */
void solis_platform_power_off(void);

/* The local time zone, as a POSIX TZ string ("CET-1CEST,M3.5.0/2,M10.5.0/3").
 * Local time (solis_platform_status, localtime) follows it from then on. */
void solis_platform_set_time_zone(const char *posix_tz);

/* Whether the clock is set from the internet (SNTP) whenever there's Wi-Fi. */
void solis_platform_set_time_auto(bool on);
/* Sets the clock by hand, in seconds since 1970 (UTC). */
void solis_platform_set_clock(int64_t epoch);

/* Finds the time zone the watch is in, from its internet address, by asking a
 * server. Needs Wi-Fi. It returns at once; poll for the outcome. */
typedef enum {
    SOLIS_LOOKUP_NONE, /* never asked */
    SOLIS_LOOKUP_RUNNING,
    SOLIS_LOOKUP_FOUND,
    SOLIS_LOOKUP_FAILED,
} solis_lookup_t;
#define SOLIS_CITY_MAX 47 /* bytes, without the terminator */
void solis_platform_time_zone_find(void);
/* `city` gets the name once found, as in solis_cities.h. It comes from outside:
 * it may be anything. */
solis_lookup_t solis_platform_time_zone_found(char *city, size_t size);

/* Free and total heap, in KB, for the recents screen. Returns false if unknown. */
bool solis_platform_memory(uint32_t *free_kb, uint32_t *total_kb);

/* Motion, from the accelerometer and gyroscope, in screen axes:
 *   x points right, y points down (as drawn), z points out of the screen at you.
 * Acceleration is in g and includes gravity, so a watch lying face up reads
 * az = +1; tilting its right edge down makes ax negative. Rotation rates are in
 * degrees per second around each axis, right-handed.
 * Returns false if there's no motion sensor. */
typedef struct {
    float ax, ay, az;
    float gx, gy, gz;
} solis_motion_t;

bool solis_platform_motion(solis_motion_t *out);

/* Wi-Fi, as a station. Everything returns at once; scanning and connecting
 * happen in the background, and the UI polls for the outcome, so no Wi-Fi
 * callback ever runs on the UI's thread. Saving networks is the UI's job
 * (solis_settings.h): the platform keeps nothing across reboots. */
typedef enum {
    SOLIS_WIFI_OFF,
    SOLIS_WIFI_IDLE, /* on, not connected */
    SOLIS_WIFI_CONNECTING,
    SOLIS_WIFI_CONNECTED, /* and has an IP address */
    SOLIS_WIFI_FAILED, /* the last connect gave up: wrong password, out of range */
} solis_wifi_state_t;

#define SOLIS_WIFI_SSID_MAX 32 /* bytes, without the terminator */
#define SOLIS_WIFI_PASSWORD_MAX 64

typedef struct {
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    int rssi; /* dBm: about -50 is strong, -80 weak */
    bool secure;
} solis_wifi_network_t;

/* False if there's no Wi-Fi at all; Settings then shows it as unavailable. */
bool solis_platform_wifi_available(void);
void solis_platform_wifi_enable(bool on);
/* Starts a scan; solis_platform_wifi_networks returns the latest results. */
void solis_platform_wifi_scan(void);
bool solis_platform_wifi_scanning(void);
/* Up to `max` networks, strongest first, each SSID once. Returns the count. */
int solis_platform_wifi_networks(solis_wifi_network_t *out, int max);
/* Joins a network: an empty password for an open one. Retries a few times,
 * then reports SOLIS_WIFI_FAILED. A lost connection is retried the same way.
 * A network that isn't there fails sooner. Trying again after that, or another
 * network, is the UI's job (solis_settings.h). A scan under way is dropped. */
void solis_platform_wifi_connect(const char *ssid, const char *password);
void solis_platform_wifi_disconnect(void);
/* The state, and the network being joined or joined (`ssid` may be NULL). */
solis_wifi_state_t solis_platform_wifi_state(char *ssid, size_t size);

/* This device on the network, as text; "" for what it doesn't have. The MAC
 * address is always there; the others only while connected. `ipv6` is the global
 * address if the network gives one, else the link-local one (fe80::...). */
typedef struct {
    char mac[18];
    char ipv4[16];
    char ipv6[46];
    int rssi; /* the signal, dBm: about -50 is strong, -80 weak. 0: none */
} solis_network_info_t;

void solis_platform_network(solis_network_info_t *out);

/* The flash, in KB: the firmware in the space set aside for it, what the store
 * (solis_store.h) holds, and the whole chip. False if it isn't known. */
typedef struct {
    uint32_t firmware, firmware_max;
    uint32_t saved, saved_max;
    uint32_t updates; /* kept free, to install the next version in */
    uint32_t files;   /* set aside for files; nothing uses it yet */
    uint32_t total;
} solis_storage_t;

bool solis_platform_storage(solis_storage_t *out);

/* Sound, through the speaker. Playing returns at once; the sound plays in the
 * background. */
typedef enum {
    SOLIS_SOUND_CHIME, /* two rising notes: Settings' test sound, and volume feedback */
    SOLIS_SOUND_CHARGING, /* softer: the cable went in */
    SOLIS_SOUND_COUNT,
} solis_sound_t;

/* False if there's no speaker; Settings then shows Sound as unavailable. */
bool solis_platform_sound_available(void);
/* 0..100; 0 is silent (muted). */
void solis_platform_set_volume(int percent);
void solis_platform_play(solis_sound_t sound);

/* The setup hotspot: Wi-Fi setup from a phone's browser, for passwords too
 * long to type on the watch. The watch opens its own network (alongside its
 * normal connection) with a random password, and serves the page in
 * ui/portal/ there; phones open it by themselves (a captive portal). Starting
 * needs Wi-Fi on. The UI shows `ssid` and `password` (and a QR code of them),
 * and takes networks submitted from the page with solis_platform_portal_take.
 * Simulator: no hotspot; the page is at http://localhost:8080. */
typedef struct {
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    char password[16];
    char url[32]; /* where the page is */
} solis_portal_t;

/* The hotspot is called after the watch's name, and something that's always the
 * same for this watch and different for others (solis_name_ssid). */
bool solis_platform_portal_start(const char *name, solis_portal_t *out);
void solis_platform_portal_stop(void);
/* Devices joined to the hotspot (simulator: 1 once the page has been used). */
int solis_platform_portal_clients(void);
/* A network submitted from the page, once: true and filled in, or false. */
bool solis_platform_portal_take(char *ssid, size_t ssid_size, char *password,
                                size_t password_size);

/* New versions of Solis, over Wi-Fi: from its releases on GitHub, or from the Mac
 * it was built on. solis_updates.h decides when. Checking and installing return at
 * once; poll for how it goes. Simulator: nothing new, unless a test says so. */
typedef enum {
    SOLIS_UPDATE_NONE, /* never checked */
    SOLIS_UPDATE_CHECKING,
    SOLIS_UPDATE_CURRENT, /* this is the latest */
    SOLIS_UPDATE_CHECK_FAILED,
    SOLIS_UPDATE_AVAILABLE,
    SOLIS_UPDATE_INSTALLING,
    SOLIS_UPDATE_INSTALL_FAILED, /* still available */
    SOLIS_UPDATE_INSTALLED,      /* and runs after a restart */
} solis_update_state_t;

typedef struct {
    solis_update_state_t state;
    bool from_mac;
    int percent;              /* while installing */
    solis_update_info_t info; /* from AVAILABLE on */
} solis_update_t;

/* `version` is the release running now: GitHub's is offered if it's newer. The
 * Mac's is offered if it's any other build. */
void solis_platform_update_check(const char *version);
void solis_platform_update_install(void);
void solis_platform_update(solis_update_t *out);
/* This version works: stop holding the one before ready to go back to. */
void solis_platform_update_keep(void);
void solis_platform_restart(void);
