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
    {"EST5EDT,M3.2.0/2,M11.1.0/2", "US Eastern"},
    {"CST6CDT,M3.2.0/2,M11.1.0/2", "US Central"},
    {"PST8PDT,M3.2.0/2,M11.1.0/2", "US Pacific"},
    {"EST5", "UTC-5, no daylight saving"},
    {"CET-1CEST,M3.5.0/2,M10.5.0/3", "Central Europe"},
    {"CST-8", "China"},
    {"JST-9", "Japan"},
};
const size_t solis_time_zone_count = sizeof solis_time_zones / sizeof solis_time_zones[0];

static int brightness = SOLIS_SETTINGS_DEFAULT_BRIGHTNESS;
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

static int clamp_brightness(int percent)
{
    return percent < 1 ? 1 : percent > 100 ? 100 : percent;
}

void solis_settings_apply(void)
{
    int32_t saved;
    brightness = solis_store_get_i32(SOLIS_SETTINGS_NS, "brightness", &saved) ? clamp_brightness((int)saved)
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
    solis_platform_set_brightness(brightness);
    solis_platform_set_time_zone(solis_time_zones[time_zone].posix);
    int32_t saved_volume, saved_mute;
    volume = solis_store_get_i32(SOLIS_SETTINGS_NS, "volume", &saved_volume) ? clamp_percent((int)saved_volume)
                                                                            : SOLIS_SETTINGS_DEFAULT_VOLUME;
    muted = solis_store_get_i32(SOLIS_SETTINGS_NS, "mute", &saved_mute) && saved_mute;
    apply_volume();
    int32_t on = 0;
    wifi_on = solis_platform_wifi_available() && solis_store_get_i32(SOLIS_SETTINGS_NS, "wifi_on", &on) && on;
    SOLIS_LOGI(TAG, "brightness %d%%, time zone %s, volume %d%%%s, Wi-Fi %s", brightness,
               solis_time_zones[time_zone].name, volume, muted ? " (muted)" : "", wifi_on ? "on" : "off");
    if (wifi_on) {
        solis_platform_wifi_enable(true);
        rejoin_saved();
    }
}

void solis_settings_stop(void)
{
    if (pending_timer) {
        lv_timer_delete(pending_timer);
        pending_timer = NULL;
    }
}

int solis_settings_brightness(void)
{
    return brightness;
}

void solis_settings_set_brightness(int percent, bool save)
{
    brightness = clamp_brightness(percent);
    solis_platform_set_brightness(brightness);
    if (save && !solis_store_set_i32(SOLIS_SETTINGS_NS, "brightness", brightness)) {
        SOLIS_LOGE(TAG, "couldn't save brightness");
    }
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
    if (!solis_store_set_str(SOLIS_SETTINGS_NS, "tz", solis_time_zones[index].posix)) {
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
    return solis_store_get_str(SOLIS_SETTINGS_NS, "wifi_ssid", ssid, size) && ssid[0];
}

static void rejoin_saved(void)
{
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    if (solis_settings_wifi_saved(ssid, sizeof ssid)) {
        solis_settings_wifi_join(ssid, NULL);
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
        solis_settings_stop();
    }
    solis_platform_wifi_enable(on);
    SOLIS_LOGI(TAG, "Wi-Fi %s", on ? "on" : "off");
    if (on) {
        rejoin_saved();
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
        if (!solis_store_set_str(SOLIS_SETTINGS_NS, "wifi_ssid", pending.ssid) ||
            !solis_store_set_str(SOLIS_SETTINGS_NS, "wifi_pass", pending.password)) {
            SOLIS_LOGE(TAG, "couldn't save the network");
        }
        SOLIS_LOGI(TAG, "joined and saved %s", pending.ssid);
    } else {
        SOLIS_LOGW(TAG, "couldn't join %s", pending.ssid);
    }
    memset(&pending, 0, sizeof pending); /* don't keep the password around */
    solis_settings_stop();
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
    } else if (!solis_settings_wifi_saved(saved, sizeof saved) || strcmp(saved, ssid) != 0 ||
               !solis_store_get_str(SOLIS_SETTINGS_NS, "wifi_pass", pending.password, sizeof pending.password)) {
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
    solis_wifi_state_t state = solis_platform_wifi_state(current, sizeof current);
    if (state != SOLIS_WIFI_OFF && strcmp(current, saved) == 0) {
        solis_settings_stop();
        solis_platform_wifi_disconnect();
    }
    SOLIS_LOGI(TAG, "forgot %s", saved);
}
