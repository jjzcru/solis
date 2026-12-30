#include "solis_settings.h"

#include <string.h>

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
    SOLIS_LOGI(TAG, "brightness %d%%, time zone %s", brightness, solis_time_zones[time_zone].name);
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
