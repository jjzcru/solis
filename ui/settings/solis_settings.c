#include "solis_settings.h"

#include <stdio.h>
#include <string.h>

#include "lvgl.h"
#include "solis_log.h"
#include "solis_platform.h"
#include "solis_store.h"

#define TAG "settings"

/* Brookesia's common time zones, then a few more. */
const solis_time_zone_t solis_time_zones[] = {
    {"UTC0", "UTC"},
    {"GMT0BST,M3.5.0/1,M10.5.0",
     "London"}, /* BST from the last Sunday of March to the last of October */
    {"EST5EDT,M3.2.0/2,M11.1.0/2", "US Eastern"},
    {"CST6CDT,M3.2.0/2,M11.1.0/2", "US Central"},
    {"PST8PDT,M3.2.0/2,M11.1.0/2", "US Pacific"},
    {"EST5", "Panama"}, /* UTC-5 all year */
    {"CET-1CEST,M3.5.0/2,M10.5.0/3", "Central Europe"},
    {"CST-8", "China"},
    {"JST-9", "Japan"},
};
const size_t solis_time_zone_count =
    sizeof solis_time_zones / sizeof solis_time_zones[0];

const int solis_screen_timeouts[] = {15, 30, 60, 300, 0};
const size_t solis_screen_timeout_count =
    sizeof solis_screen_timeouts / sizeof solis_screen_timeouts[0];

static int brightness = SOLIS_SETTINGS_DEFAULT_BRIGHTNESS;
static int screen_timeout = SOLIS_SETTINGS_DEFAULT_SCREEN_TIMEOUT;
static bool raise_to_wake = true;
static bool tap_to_wake = true;
static bool battery_percentage;
static bool low_power;
static size_t time_zone;
static bool wifi_on;
static int volume = SOLIS_SETTINGS_DEFAULT_VOLUME;
static bool muted;

static int clamp_percent(int percent)
{
    return percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

static void apply_volume(void)
{
    solis_platform_set_volume(muted ? 0 : volume);
}

/* A join waiting for its outcome, saved if it succeeds. */
static struct {
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    char password[SOLIS_WIFI_PASSWORD_MAX + 1];
} pending;
static lv_timer_t *pending_timer;

static void rejoin_saved(void);

/* Trying the saved network again after a failure; runs while Wi-Fi is on. */
static struct {
    lv_timer_t *timer;
    bool waiting; /* a join failed, at failed_at */
    uint32_t failed_at;
    uint32_t delay; /* from the failure to the next try */
} retry;

static void start_retrying(void);

/* The setup hotspot. */
static struct {
    bool running;
    solis_portal_t info;
    uint32_t active_at; /* started, or last submission */
    uint32_t joined_at; /* when the submitted network connected; 0 not yet */
    char joining[SOLIS_WIFI_SSID_MAX + 1];
} portal;
static lv_timer_t *portal_timer;

static int clamp_brightness(int percent)
{
    return percent < 1 ? 1 : percent > 100 ? 100 : percent;
}

static void apply_brightness(void)
{
    solis_platform_set_brightness(low_power ? clamp_brightness(brightness / 2)
                                            : brightness);
}

void solis_settings_apply(void)
{
    int32_t saved;
    brightness = solis_store_get_i32(SOLIS_SETTINGS_NS, "brightness", &saved)
                     ? clamp_brightness((int)saved)
                     : SOLIS_SETTINGS_DEFAULT_BRIGHTNESS;
    char tz[64];
    time_zone = 0;
    if (solis_store_get_str(SOLIS_SETTINGS_NS, "tz", tz, sizeof tz)) {
        for (size_t i = 0; i < solis_time_zone_count; i++) {
            if (strcmp(solis_time_zones[i].posix, tz) == 0) {
                time_zone = i;
            }
        }
    }
    int32_t saved_low_power;
    low_power =
        solis_store_get_i32(SOLIS_SETTINGS_NS, "low_power", &saved_low_power) &&
        saved_low_power;
    apply_brightness();
    solis_platform_set_time_zone(solis_time_zones[time_zone].posix);
    int32_t saved_timeout;
    screen_timeout = SOLIS_SETTINGS_DEFAULT_SCREEN_TIMEOUT;
    if (solis_store_get_i32(SOLIS_SETTINGS_NS, "timeout", &saved_timeout)) {
        for (size_t i = 0; i < solis_screen_timeout_count; i++) {
            if (solis_screen_timeouts[i] == saved_timeout) {
                screen_timeout = (int)saved_timeout;
            }
        }
    }
    int32_t saved_raise;
    raise_to_wake =
        !solis_store_get_i32(SOLIS_SETTINGS_NS, "raise", &saved_raise) ||
        saved_raise;
    int32_t saved_tap;
    tap_to_wake =
        !solis_store_get_i32(SOLIS_SETTINGS_NS, "tap", &saved_tap) || saved_tap;
    int32_t saved_percentage;
    battery_percentage =
        solis_store_get_i32(SOLIS_SETTINGS_NS, "batt_pct", &saved_percentage) &&
        saved_percentage;
    int32_t saved_volume, saved_mute;
    volume = solis_store_get_i32(SOLIS_SETTINGS_NS, "volume", &saved_volume)
                 ? clamp_percent((int)saved_volume)
                 : SOLIS_SETTINGS_DEFAULT_VOLUME;
    muted = solis_store_get_i32(SOLIS_SETTINGS_NS, "mute", &saved_mute) &&
            saved_mute;
    apply_volume();
    int32_t on = 0;
    wifi_on = solis_platform_wifi_available() &&
              solis_store_get_i32(SOLIS_SETTINGS_NS, "wifi_on", &on) && on;
    SOLIS_LOGI(TAG, "brightness %d%%, time zone %s, volume %d%%%s, Wi-Fi %s",
               brightness, solis_time_zones[time_zone].name, volume,
               muted ? " (muted)" : "", wifi_on ? "on" : "off");
    if (wifi_on) {
        solis_platform_wifi_enable(true);
        rejoin_saved();
        start_retrying();
    }
}

/* Stops waiting for a join's outcome. */
static void stop_watching_join(void)
{
    if (pending_timer) {
        lv_timer_delete(pending_timer);
        pending_timer = NULL;
    }
}

void solis_settings_stop(void)
{
    solis_settings_portal_stop();
    stop_watching_join();
    if (retry.timer) {
        lv_timer_delete(retry.timer);
        retry.timer = NULL;
    }
}

int solis_settings_brightness(void)
{
    return brightness;
}

void solis_settings_set_brightness(int percent, bool save)
{
    brightness = clamp_brightness(percent);
    apply_brightness();
    if (save &&
        !solis_store_set_i32(SOLIS_SETTINGS_NS, "brightness", brightness)) {
        SOLIS_LOGE(TAG, "couldn't save brightness");
    }
}

int solis_settings_screen_timeout(void)
{
    return screen_timeout;
}

void solis_settings_set_screen_timeout(int seconds)
{
    for (size_t i = 0; i < solis_screen_timeout_count; i++) {
        if (solis_screen_timeouts[i] == seconds) {
            screen_timeout = seconds;
            if (!solis_store_set_i32(SOLIS_SETTINGS_NS, "timeout", seconds)) {
                SOLIS_LOGE(TAG, "couldn't save the screen timeout");
            }
            SOLIS_LOGI(TAG, "screen off after %d s%s", seconds,
                       seconds ? "" : " (never)");
            return;
        }
    }
}

bool solis_settings_raise_to_wake(void)
{
    return raise_to_wake;
}

void solis_settings_set_raise_to_wake(bool on)
{
    raise_to_wake = on;
    if (!solis_store_set_i32(SOLIS_SETTINGS_NS, "raise", on)) {
        SOLIS_LOGE(TAG, "couldn't save raise to wake");
    }
    SOLIS_LOGI(TAG, "raise to wake %s", on ? "on" : "off");
}

bool solis_settings_tap_to_wake(void)
{
    return tap_to_wake;
}

void solis_settings_set_tap_to_wake(bool on)
{
    tap_to_wake = on;
    if (!solis_store_set_i32(SOLIS_SETTINGS_NS, "tap", on)) {
        SOLIS_LOGE(TAG, "couldn't save tap to wake");
    }
    SOLIS_LOGI(TAG, "tap to wake %s", on ? "on" : "off");
}

bool solis_settings_battery_percentage(void)
{
    return battery_percentage;
}

void solis_settings_set_battery_percentage(bool on)
{
    battery_percentage = on;
    if (!solis_store_set_i32(SOLIS_SETTINGS_NS, "batt_pct", on)) {
        SOLIS_LOGE(TAG, "couldn't save battery percentage");
    }
    SOLIS_LOGI(TAG, "battery percentage %s", on ? "on" : "off");
}

bool solis_settings_low_power(void)
{
    return low_power;
}

void solis_settings_set_low_power(bool on)
{
    low_power = on;
    apply_brightness();
    if (!solis_store_set_i32(SOLIS_SETTINGS_NS, "low_power", on)) {
        SOLIS_LOGE(TAG, "couldn't save Low Power Mode");
    }
    SOLIS_LOGI(TAG, "Low Power Mode %s", on ? "on" : "off");
}

int solis_settings_screen_timeout_now(void)
{
    return low_power ? SOLIS_LOW_POWER_TIMEOUT : screen_timeout;
}

int solis_settings_volume(void)
{
    return volume;
}

void solis_settings_set_volume(int percent, bool save)
{
    volume = clamp_percent(percent);
    apply_volume();
    if (save && !solis_store_set_i32(SOLIS_SETTINGS_NS, "volume", volume)) {
        SOLIS_LOGE(TAG, "couldn't save the volume");
    }
}

bool solis_settings_muted(void)
{
    return muted;
}

void solis_settings_set_muted(bool on)
{
    muted = on;
    apply_volume();
    if (!solis_store_set_i32(SOLIS_SETTINGS_NS, "mute", on)) {
        SOLIS_LOGE(TAG, "couldn't save mute");
    }
    SOLIS_LOGI(TAG, "sound %s", on ? "muted" : "on");
}

size_t solis_settings_time_zone(void)
{
    return time_zone;
}

void solis_settings_set_time_zone(size_t index)
{
    if (index >= solis_time_zone_count) {
        return;
    }
    time_zone = index;
    solis_platform_set_time_zone(solis_time_zones[index].posix);
    if (!solis_store_set_str(SOLIS_SETTINGS_NS, "tz",
                             solis_time_zones[index].posix)) {
        SOLIS_LOGE(TAG, "couldn't save the time zone");
    }
    SOLIS_LOGI(TAG, "time zone: %s", solis_time_zones[index].name);
}

/* ---- Wi-Fi ---- */

bool solis_settings_wifi_enabled(void)
{
    return wifi_on;
}

bool solis_settings_wifi_saved(char *ssid, size_t size)
{
    return solis_store_get_str(SOLIS_SETTINGS_NS, "wifi_ssid", ssid, size) &&
           ssid[0];
}

static void rejoin_saved(void)
{
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    if (solis_settings_wifi_saved(ssid, sizeof ssid)) {
        solis_settings_wifi_join(ssid, NULL);
    }
}

static void retry_tick(lv_timer_t *timer)
{
    (void)timer;
    char saved[SOLIS_WIFI_SSID_MAX + 1];
    solis_wifi_state_t state = solis_platform_wifi_state(NULL, 0);
    if (state == SOLIS_WIFI_CONNECTED) {
        retry.delay = SOLIS_WIFI_RETRY_MIN_MS;
    }
    /* The hotspot follows the station's channel, so a try would disturb the
     * phone using it. */
    if (state != SOLIS_WIFI_FAILED || portal.running ||
        !solis_settings_wifi_saved(saved, sizeof saved)) {
        retry.waiting = false;
        return;
    }
    if (!retry.waiting) {
        retry.waiting = true;
        retry.failed_at = lv_tick_get();
    } else if (lv_tick_elaps(retry.failed_at) >= retry.delay) {
        retry.waiting = false;
        retry.delay = LV_MIN(retry.delay * 2, SOLIS_WIFI_RETRY_MAX_MS);
        rejoin_saved();
    }
}

static void start_retrying(void)
{
    retry.waiting = false;
    retry.delay = SOLIS_WIFI_RETRY_MIN_MS;
    if (!retry.timer) {
        retry.timer = lv_timer_create(retry_tick, 1000, NULL);
    }
}

void solis_settings_set_wifi_enabled(bool on)
{
    if (on && !solis_platform_wifi_available()) {
        return;
    }
    wifi_on = on;
    solis_store_set_i32(SOLIS_SETTINGS_NS, "wifi_on", on);
    if (!on) {
        solis_settings_stop(); /* any join, and the hotspot */
    }
    solis_platform_wifi_enable(on);
    SOLIS_LOGI(TAG, "Wi-Fi %s", on ? "on" : "off");
    if (on) {
        rejoin_saved();
        start_retrying();
    }
}

/* Waits for the join to end; saves the network if it worked. */
static void watch_join(lv_timer_t *timer)
{
    (void)timer;
    char ssid[SOLIS_WIFI_SSID_MAX + 1] = "";
    solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
    if (state == SOLIS_WIFI_CONNECTING) {
        return;
    }
    if (state == SOLIS_WIFI_CONNECTED && strcmp(ssid, pending.ssid) == 0) {
        if (!solis_store_set_str(SOLIS_SETTINGS_NS, "wifi_ssid",
                                 pending.ssid) ||
            !solis_store_set_str(SOLIS_SETTINGS_NS, "wifi_pass",
                                 pending.password)) {
            SOLIS_LOGE(TAG, "couldn't save the network");
        }
        SOLIS_LOGI(TAG, "joined and saved %s", pending.ssid);
    } else {
        SOLIS_LOGW(TAG, "couldn't join %s", pending.ssid);
    }
    memset(&pending, 0, sizeof pending); /* don't keep the password around */
    stop_watching_join();
}

void solis_settings_wifi_join(const char *ssid, const char *password)
{
    if (!wifi_on || !ssid || !ssid[0] || strlen(ssid) > SOLIS_WIFI_SSID_MAX) {
        return;
    }
    char saved[SOLIS_WIFI_SSID_MAX + 1];
    memset(&pending, 0, sizeof pending);
    snprintf(pending.ssid, sizeof pending.ssid, "%s", ssid);
    if (password) {
        snprintf(pending.password, sizeof pending.password, "%s", password);
    } else if (!solis_settings_wifi_saved(saved, sizeof saved) ||
               strcmp(saved, ssid) != 0 ||
               !solis_store_get_str(SOLIS_SETTINGS_NS, "wifi_pass",
                                    pending.password,
                                    sizeof pending.password)) {
        pending.password[0] = '\0'; /* not saved: try it as an open network */
    }
    SOLIS_LOGI(TAG, "joining %s", ssid);
    solis_platform_wifi_connect(pending.ssid, pending.password);
    if (!pending_timer) {
        pending_timer = lv_timer_create(watch_join, 250, NULL);
    }
}

void solis_settings_wifi_forget(void)
{
    char saved[SOLIS_WIFI_SSID_MAX + 1], current[SOLIS_WIFI_SSID_MAX + 1] = "";
    if (!solis_settings_wifi_saved(saved, sizeof saved)) {
        return;
    }
    solis_store_erase(SOLIS_SETTINGS_NS, "wifi_ssid");
    solis_store_erase(SOLIS_SETTINGS_NS, "wifi_pass");
    solis_wifi_state_t state =
        solis_platform_wifi_state(current, sizeof current);
    if (state != SOLIS_WIFI_OFF && strcmp(current, saved) == 0) {
        stop_watching_join();
        solis_platform_wifi_disconnect();
    }
    SOLIS_LOGI(TAG, "forgot %s", saved);
}

/* ---- the setup hotspot ---- */

static void portal_tick(lv_timer_t *timer)
{
    (void)timer;
    char ssid[SOLIS_WIFI_SSID_MAX + 1], password[SOLIS_WIFI_PASSWORD_MAX + 1];
    if (solis_platform_portal_take(ssid, sizeof ssid, password,
                                   sizeof password)) {
        snprintf(portal.joining, sizeof portal.joining, "%s", ssid);
        portal.active_at = lv_tick_get();
        portal.joined_at = 0;
        SOLIS_LOGI(TAG, "network from the phone: %s", ssid);
        solis_settings_wifi_join(ssid, password);
        memset(password, 0, sizeof password);
    }
    if (portal.joining[0] && !portal.joined_at) {
        char now[SOLIS_WIFI_SSID_MAX + 1];
        if (solis_platform_wifi_state(now, sizeof now) ==
                SOLIS_WIFI_CONNECTED &&
            strcmp(now, portal.joining) == 0) {
            portal.joined_at = lv_tick_get();
            if (!portal.joined_at) {
                portal.joined_at = 1; /* 0 means "not yet" */
            }
        }
    }
    if (portal.joined_at &&
        lv_tick_elaps(portal.joined_at) >= SOLIS_PORTAL_LINGER_MS) {
        SOLIS_LOGI(TAG, "joined %s from the phone; closing the hotspot",
                   portal.joining);
        solis_settings_portal_stop();
    } else if (!portal.joined_at &&
               lv_tick_elaps(portal.active_at) >= SOLIS_PORTAL_IDLE_MS) {
        SOLIS_LOGI(TAG,
                   "nothing from the phone for %d minutes; closing the hotspot",
                   SOLIS_PORTAL_IDLE_MS / 60000);
        solis_settings_portal_stop();
    }
}

bool solis_settings_portal_start(void)
{
    if (portal.running) {
        return true;
    }
    if (!solis_platform_wifi_available()) {
        return false;
    }
    if (!wifi_on) {
        solis_settings_set_wifi_enabled(true);
    }
    if (!solis_platform_portal_start(&portal.info)) {
        SOLIS_LOGE(TAG, "couldn't start the setup hotspot");
        return false;
    }
    portal.running = true;
    portal.active_at = lv_tick_get();
    portal.joined_at = 0;
    portal.joining[0] = '\0';
    portal_timer = lv_timer_create(portal_tick, 250, NULL);
    solis_platform_wifi_scan(); /* the page's first list */
    SOLIS_LOGI(TAG, "setup hotspot %s, page %s", portal.info.ssid,
               portal.info.url);
    return true;
}

void solis_settings_portal_stop(void)
{
    if (!portal.running) {
        return;
    }
    solis_platform_portal_stop();
    if (portal_timer) {
        lv_timer_delete(portal_timer);
        portal_timer = NULL;
    }
    portal.running = false;
    memset(portal.info.password, 0, sizeof portal.info.password);
    SOLIS_LOGI(TAG, "setup hotspot closed");
}

const solis_portal_t *solis_settings_portal(void)
{
    return portal.running ? &portal.info : NULL;
}

const char *solis_settings_portal_joining(void)
{
    return portal.joining;
}
