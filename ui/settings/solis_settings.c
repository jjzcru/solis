#include "solis_settings.h"

#include <stdio.h>
#include <string.h>

#include "lvgl.h"
#include "solis_cities.h"
#include "solis_dnd.h"
#include "solis_log.h"
#include "solis_name.h"
#include "solis_platform.h"
#include "solis_screen.h"
#include "solis_store.h"
#include "solis_updates.h"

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
static size_t time_zone; /* solis_time_zone_count: `city` instead */
static const solis_city_t *city;
static bool time_zone_auto;
static bool time_auto = true;
static bool hours_24 = true;
static bool airplane, airplane_wifi; /* and Wi-Fi was on before it */
static bool light;
#define LIGHT_TIMES ((solis_schedule_t){7 * 60, 19 * 60})
static bool light_auto;
static solis_schedule_t light_times = LIGHT_TIMES;
static bool month_first;
static char action[32];
static char name[SOLIS_NAME_MAX + 1] = SOLIS_NAME_DEFAULT;
static bool wifi_on;
static int volume = SOLIS_SETTINGS_DEFAULT_VOLUME;
static bool muted;
static bool charging_sound = true;
static solis_dnd_t dnd;

static int clamp_percent(int percent)
{
    return percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

static void apply_volume(void)
{
    solis_platform_set_volume(muted ? 0 : volume);
}

static bool load_flag(const char *key, bool by_default)
{
    int32_t saved;
    return solis_store_get_i32(SOLIS_SETTINGS_NS, key, &saved) ? saved != 0
                                                              : by_default;
}

static void save_flag(const char *key, bool on)
{
    if (!solis_store_set_i32(SOLIS_SETTINGS_NS, key, on)) {
        SOLIS_LOGE(TAG, "couldn't save %s", key);
    }
}

static const solis_city_t *find_city(const char *name)
{
    for (size_t i = 0; i < solis_city_count; i++) {
        if (strcmp(solis_cities[i].name, name) == 0) {
            return &solis_cities[i];
        }
    }
    return NULL;
}

/* Looking up the time zone; runs while that's automatic. */
static struct {
    lv_timer_t *timer;
    solis_zone_state_t state;
    uint32_t done_at; /* the last answer, or failure */
    uint32_t wait;    /* before the next try after a failure */
} zone;
static void start_finding_zone(void);

/* A join waiting for its outcome, saved if it succeeds. */
static struct {
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    char password[SOLIS_WIFI_PASSWORD_MAX + 1];
} pending;
static lv_timer_t *pending_timer;

/* The saved networks: the last one used first. */
static solis_networks_t networks;
static void load_networks(void);

/* Looking for a saved network; runs while Wi-Fi is on. */
#define MAX_FOUND 20
static struct {
    lv_timer_t *timer;
    enum {
        LOOK_NO,      /* connected, connecting, or not wanted */
        LOOK_HOLD,    /* a join the user asked for failed */
        LOOK_SCAN,    /* searching */
        LOOK_JOINING, /* one of them */
        LOOK_WAIT,    /* none in range: again after `delay` */
    } step;
    bool asked; /* the join under way is the user's */
    uint32_t since;
    uint32_t delay;
    bool tried[SOLIS_WIFI_SAVED_MAX]; /* since this search */
    bool lit;
} look;
static void start_looking(void);
static void join_network(const char *ssid, const char *password);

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

int solis_settings_brightness_now(void)
{
    return low_power ? clamp_brightness(brightness / 2) : brightness;
}

static void apply_brightness(void)
{
    solis_platform_set_brightness(solis_settings_brightness_now());
}

/* All of them but Wi-Fi's. */
static void load(void)
{
    int32_t saved;
    brightness = solis_store_get_i32(SOLIS_SETTINGS_NS, "brightness", &saved)
                     ? clamp_brightness((int)saved)
                     : SOLIS_SETTINGS_DEFAULT_BRIGHTNESS;
    char tz[64], city_name[SOLIS_CITY_MAX + 1];
    time_zone = 0;
    /* By its name, so that new rules in an update are followed. */
    city = solis_store_get_str(SOLIS_SETTINGS_NS, "tz_city", city_name,
                               sizeof city_name)
               ? find_city(city_name)
               : NULL;
    if (city) {
        time_zone = solis_time_zone_count;
    } else if (solis_store_get_str(SOLIS_SETTINGS_NS, "tz", tz, sizeof tz)) {
        for (size_t i = 0; i < solis_time_zone_count; i++) {
            if (strcmp(solis_time_zones[i].posix, tz) == 0) {
                time_zone = i;
            }
        }
    }
    time_zone_auto = load_flag("tz_auto", false);
    time_auto = load_flag("time_auto", true);
    hours_24 = load_flag("h24", true);
    airplane = load_flag("airplane", false);
    airplane_wifi = load_flag("air_wifi", false);
    light = load_flag("light", false);
    light_auto = load_flag("light_auto", false);
    int32_t times = -1;
    solis_store_get_i32(SOLIS_SETTINGS_NS, "light_times", &times);
    light_times = solis_schedule_unpack(times, LIGHT_TIMES);
    month_first = load_flag("month_first", false);
    if (!solis_store_get_str(SOLIS_SETTINGS_NS, "action", action,
                             sizeof action)) {
        snprintf(action, sizeof action, "none");
    }
    char saved_name[sizeof name];
    solis_name_clean(solis_store_get_str(SOLIS_SETTINGS_NS, "name", saved_name,
                                         sizeof saved_name)
                         ? saved_name
                         : "",
                     name);
    int32_t saved_low_power;
    low_power =
        solis_store_get_i32(SOLIS_SETTINGS_NS, "low_power", &saved_low_power) &&
        saved_low_power;
    apply_brightness();
    solis_platform_set_time_zone(city ? city->posix
                                      : solis_time_zones[time_zone].posix);
    solis_platform_set_time_auto(time_auto);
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
    charging_sound = load_flag("charge_snd", true);
    int32_t saved_times = -1;
    solis_store_get_i32(SOLIS_SETTINGS_NS, "dnd_times", &saved_times);
    dnd = (solis_dnd_t){
        .by_hand = load_flag("dnd", false),
        .scheduled = load_flag("dnd_daily", false),
        .schedule =
            solis_schedule_unpack(saved_times, SOLIS_SETTINGS_DEFAULT_DND),
    };
}

void solis_settings_apply(void)
{
    load();
    int32_t on = 0;
    load_networks();
    wifi_on = solis_platform_wifi_available() &&
              solis_store_get_i32(SOLIS_SETTINGS_NS, "wifi_on", &on) && on;
    SOLIS_LOGI(TAG, "brightness %d%%, time zone %s, volume %d%%%s, Wi-Fi %s",
               brightness, solis_settings_time_zone_name(), volume,
               muted ? " (muted)" : "", wifi_on ? "on" : "off");
    if (wifi_on) {
        solis_platform_wifi_enable(true);
        start_looking();
    }
    if (time_zone_auto) {
        start_finding_zone();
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

static void stop_wifi(void)
{
    solis_settings_portal_stop();
    stop_watching_join();
    if (look.timer) {
        lv_timer_delete(look.timer);
        look.timer = NULL;
    }
    look.step = LOOK_NO;
}

void solis_settings_stop(void)
{
    stop_wifi();
    if (zone.timer) {
        lv_timer_delete(zone.timer);
        zone.timer = NULL;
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

bool solis_settings_charging_sound(void)
{
    return charging_sound;
}

void solis_settings_set_charging_sound(bool on)
{
    charging_sound = on;
    save_flag("charge_snd", on);
    SOLIS_LOGI(TAG, "charging sound %s", on ? "on" : "off");
}

/* ---- Do Not Disturb ---- */

static solis_dnd_time_t dnd_time(void)
{
    solis_dnd_time_t now;
    solis_status_t status;
    solis_platform_status(&status);
    now.known = solis_platform_clock(&now.epoch) && status.time_valid;
    now.minute = status.hour * 60 + status.minute;
    return now;
}

bool solis_settings_dnd_now(void)
{
    /* Without a schedule there's no need to ask for the time. */
    return dnd.by_hand || (dnd.scheduled && solis_dnd_on(&dnd, dnd_time()));
}

void solis_settings_set_dnd(bool on)
{
    solis_dnd_switch(&dnd, on, dnd_time());
    save_flag("dnd", dnd.by_hand);
    SOLIS_LOGI(TAG, "Do Not Disturb %s", on ? "on" : "off");
}

bool solis_settings_dnd_scheduled(void)
{
    return dnd.scheduled;
}

void solis_settings_set_dnd_scheduled(bool on)
{
    dnd.scheduled = on;
    dnd.off_until = 0;
    save_flag("dnd_daily", on);
}

solis_schedule_t solis_settings_dnd_schedule(void)
{
    return dnd.schedule;
}

void solis_settings_set_dnd_schedule(solis_schedule_t schedule)
{
    dnd.schedule = schedule;
    dnd.off_until = 0;
    if (!solis_store_set_i32(SOLIS_SETTINGS_NS, "dnd_times",
                             solis_schedule_pack(schedule))) {
        SOLIS_LOGE(TAG, "couldn't save Do Not Disturb's times");
    }
}

size_t solis_settings_time_zone(void)
{
    return time_zone;
}

static void apply_time_zone(const char *posix)
{
    solis_platform_set_time_zone(posix);
    if (!solis_store_set_str(SOLIS_SETTINGS_NS, "tz", posix)) {
        SOLIS_LOGE(TAG, "couldn't save the time zone");
    }
    SOLIS_LOGI(TAG, "time zone: %s", solis_settings_time_zone_name());
}

void solis_settings_set_time_zone(size_t index)
{
    if (index >= solis_time_zone_count) {
        return;
    }
    time_zone = index;
    city = NULL;
    solis_store_erase(SOLIS_SETTINGS_NS, "tz_city");
    apply_time_zone(solis_time_zones[index].posix);
}

const char *solis_settings_city(void)
{
    return city ? city->name : "";
}

bool solis_settings_set_city(const char *name)
{
    const solis_city_t *wanted = find_city(name);
    if (!wanted) {
        return false;
    }
    city = wanted;
    time_zone = solis_time_zone_count;
    if (!solis_store_set_str(SOLIS_SETTINGS_NS, "tz_city", city->name)) {
        SOLIS_LOGE(TAG, "couldn't save the city");
    }
    apply_time_zone(city->posix);
    return true;
}

const char *solis_settings_time_zone_name(void)
{
    if (!city) {
        return solis_time_zones[time_zone].name;
    }
    static char name[SOLIS_CITY_MAX + 1];
    snprintf(name, sizeof name, "%s", strrchr(city->name, '/') + 1);
    for (char *c = name; *c; c++) {
        if (*c == '_') {
            *c = ' ';
        }
    }
    return name;
}

/* ---- finding the time zone ---- */

static void ask_zone(void)
{
    zone.state = SOLIS_ZONE_FINDING;
    solis_platform_time_zone_find();
}

static void zone_tick(lv_timer_t *timer)
{
    (void)timer;
    if (solis_platform_wifi_state(NULL, 0) != SOLIS_WIFI_CONNECTED) {
        zone.state = SOLIS_ZONE_NO_WIFI;
        return;
    }
    if (zone.state == SOLIS_ZONE_NO_WIFI) { /* just connected */
        zone.wait = SOLIS_ZONE_RETRY_MIN_MS;
        ask_zone();
        return;
    }
    if (zone.state != SOLIS_ZONE_FINDING) {
        bool failed = zone.state == SOLIS_ZONE_FAILED;
        if (lv_tick_elaps(zone.done_at) >=
            (failed ? zone.wait : SOLIS_ZONE_AGAIN_MS)) {
            if (failed) {
                zone.wait = LV_MIN(zone.wait * 2, SOLIS_ZONE_RETRY_MAX_MS);
            }
            ask_zone();
        }
        return;
    }
    char name[SOLIS_CITY_MAX + 1];
    solis_lookup_t outcome = solis_platform_time_zone_found(name, sizeof name);
    if (outcome == SOLIS_LOOKUP_RUNNING) {
        return;
    }
    zone.done_at = lv_tick_get();
    zone.state = SOLIS_ZONE_FAILED;
    if (outcome == SOLIS_LOOKUP_FOUND) {
        /* Saved only when it changes, to spare the flash. */
        if (strcmp(name, solis_settings_city()) == 0 ||
            solis_settings_set_city(name)) {
            zone.state = SOLIS_ZONE_SET;
            zone.wait = SOLIS_ZONE_RETRY_MIN_MS;
        } else {
            SOLIS_LOGW(TAG, "found an unknown time zone");
        }
    }
}

static void start_finding_zone(void)
{
    zone.state = SOLIS_ZONE_NO_WIFI;
    if (!zone.timer) {
        zone.timer = lv_timer_create(zone_tick, 1000, NULL);
    }
}

bool solis_settings_time_zone_auto(void)
{
    return time_zone_auto;
}

void solis_settings_set_time_zone_auto(bool on)
{
    time_zone_auto = on;
    save_flag("tz_auto", on);
    SOLIS_LOGI(TAG, "time zone set %s", on ? "automatically" : "by hand");
    if (on) {
        start_finding_zone();
    } else if (zone.timer) {
        lv_timer_delete(zone.timer);
        zone.timer = NULL;
    }
}

solis_zone_state_t solis_settings_time_zone_state(void)
{
    return time_zone_auto ? zone.state : SOLIS_ZONE_MANUAL;
}

bool solis_settings_time_auto(void)
{
    return time_auto;
}

void solis_settings_set_time_auto(bool on)
{
    time_auto = on;
    save_flag("time_auto", on);
    solis_platform_set_time_auto(on);
    SOLIS_LOGI(TAG, "clock set %s", on ? "automatically" : "by hand");
}

bool solis_settings_24_hour(void)
{
    return hours_24;
}

void solis_settings_set_24_hour(bool on)
{
    hours_24 = on;
    save_flag("h24", on);
}

const char *solis_settings_format_time(int hour, int minute, bool suffix,
                                       char *out, size_t size)
{
    if (hours_24) {
        snprintf(out, size, "%02d:%02d", hour, minute);
    } else {
        snprintf(out, size, "%d:%02d%s", hour % 12 ? hour % 12 : 12, minute,
                 !suffix     ? ""
                 : hour < 12 ? " AM"
                             : " PM");
    }
    return out;
}

bool solis_settings_airplane(void)
{
    return airplane;
}

void solis_settings_set_airplane(bool on)
{
    if (on == airplane) {
        return;
    }
    airplane = on;
    save_flag("airplane", on);
    SOLIS_LOGI(TAG, "airplane mode %s", on ? "on" : "off");
    if (on) {
        airplane_wifi = wifi_on;
        save_flag("air_wifi", airplane_wifi);
        if (wifi_on) {
            solis_settings_set_wifi_enabled(false);
        }
    } else if (airplane_wifi && !wifi_on) {
        solis_settings_set_wifi_enabled(true);
    }
}

bool solis_settings_light(void)
{
    return light;
}

static void show_light(bool on)
{
    if (on != light) {
        light = on;
        save_flag("light", on); /* so a restart without the time keeps it */
    }
}

void solis_settings_set_light(bool on)
{
    if (light_auto) {
        light_auto = false;
        save_flag("light_auto", false);
    }
    show_light(on);
}

bool solis_settings_light_auto(void)
{
    return light_auto;
}

void solis_settings_set_light_auto(void)
{
    light_auto = true;
    save_flag("light_auto", true);
    solis_settings_refresh_light();
}

solis_schedule_t solis_settings_light_times(void)
{
    return light_times;
}

void solis_settings_set_light_times(solis_schedule_t times)
{
    light_times = times;
    if (!solis_store_set_i32(SOLIS_SETTINGS_NS, "light_times",
                             solis_schedule_pack(times))) {
        SOLIS_LOGE(TAG, "couldn't save the light appearance's times");
    }
    solis_settings_refresh_light();
}

void solis_settings_refresh_light(void)
{
    solis_status_t status;
    solis_platform_status(&status);
    if (light_auto && status.time_valid) {
        show_light(solis_schedule_covers(light_times,
                                         status.hour * 60 + status.minute));
    }
}

bool solis_settings_month_first(void)
{
    return month_first;
}

void solis_settings_set_month_first(bool on)
{
    month_first = on;
    save_flag("month_first", on);
}

const char *solis_settings_action(void)
{
    return action;
}

void solis_settings_set_action(const char *id)
{
    snprintf(action, sizeof action, "%s", id);
    if (!solis_store_set_str(SOLIS_SETTINGS_NS, "action", action)) {
        SOLIS_LOGE(TAG, "couldn't save the action");
    }
}

const char *solis_settings_name(void)
{
    return name;
}

void solis_settings_set_name(const char *typed)
{
    solis_name_clean(typed, name);
    if (!solis_store_set_str(SOLIS_SETTINGS_NS, "name", name)) {
        SOLIS_LOGE(TAG, "couldn't save the name");
    }
}

/* ---- Wi-Fi ---- */

bool solis_settings_wifi_enabled(void)
{
    return wifi_on;
}

static void save_networks(void)
{
    static unsigned char stored[SOLIS_NETWORKS_STORED_MAX];
    size_t size = solis_networks_store(&networks, stored);
    if (!solis_store_set_blob(SOLIS_SETTINGS_NS, "wifi_nets", stored, size)) {
        SOLIS_LOGE(TAG, "couldn't save the networks");
    }
    memset(stored, 0, sizeof stored); /* it has the passwords */
}

/* Puts a network first: it's the last one used. */
static void remember(const char *ssid, const char *password)
{
    if (solis_networks_remember(&networks, ssid, password)) {
        save_networks(); /* otherwise spare the flash */
    }
}

static void load_networks(void)
{
    static unsigned char stored[SOLIS_NETWORKS_STORED_MAX];
    size_t size = sizeof stored;
    bool loaded =
        solis_store_get_blob(SOLIS_SETTINGS_NS, "wifi_nets", stored, &size) &&
        solis_networks_load(stored, size, &networks);
    memset(stored, 0, sizeof stored);
    if (loaded) {
        return;
    }
    memset(&networks, 0, sizeof networks);
    /* Before there were several, the one network was two strings. */
    char ssid[SOLIS_WIFI_SSID_MAX + 1], password[SOLIS_WIFI_PASSWORD_MAX + 1];
    if (solis_store_get_str(SOLIS_SETTINGS_NS, "wifi_ssid", ssid,
                            sizeof ssid) &&
        ssid[0]) {
        if (!solis_store_get_str(SOLIS_SETTINGS_NS, "wifi_pass", password,
                                 sizeof password)) {
            password[0] = '\0';
        }
        remember(ssid, password);
        solis_store_erase(SOLIS_SETTINGS_NS, "wifi_ssid");
        solis_store_erase(SOLIS_SETTINGS_NS, "wifi_pass");
    }
}

static int find_network(const char *ssid)
{
    return solis_networks_find(&networks, ssid);
}

int solis_settings_wifi_saved_count(void)
{
    return networks.count;
}

const char *solis_settings_wifi_saved(int i)
{
    return i >= 0 && i < networks.count ? networks.list[i].ssid : "";
}

bool solis_settings_wifi_is_saved(const char *ssid)
{
    return find_network(ssid) >= 0;
}

/* ---- looking for a saved network ---- */

static void search(void)
{
    memset(look.tried, 0, sizeof look.tried);
    look.step = LOOK_SCAN;
    solis_platform_wifi_scan();
}

/* Joins the strongest one found that hasn't been tried, or waits. */
static void join_best(void)
{
    static solis_wifi_network_t found[MAX_FOUND]; /* strongest first */
    int count = solis_platform_wifi_networks(found, MAX_FOUND);
    for (int i = 0; i < count; i++) {
        int known = find_network(found[i].ssid);
        /* An open network that took a saved one's name isn't that one. */
        if (known < 0 || networks.list[known].by_hand || look.tried[known] ||
            found[i].secure != (networks.list[known].password[0] != '\0')) {
            continue;
        }
        look.tried[known] = true;
        look.step = LOOK_JOINING;
        look.asked = false;
        join_network(found[i].ssid, NULL);
        return;
    }
    SOLIS_LOGI(TAG, "%d networks in range, none to join", count);
    look.step = LOOK_WAIT;
    look.since = lv_tick_get();
}

static void look_tick(lv_timer_t *timer)
{
    (void)timer;
    bool lit = solis_screen_is_on(), woke = lit && !look.lit;
    look.lit = lit;
    solis_wifi_state_t state = solis_platform_wifi_state(NULL, 0);
    if (state == SOLIS_WIFI_CONNECTED) {
        look.step = LOOK_NO;
        look.asked = false;
        look.delay = SOLIS_WIFI_RETRY_MIN_MS;
        return;
    }
    /* The hotspot follows the station's channel, so a try would disturb the
     * phone using it. */
    if (state == SOLIS_WIFI_CONNECTING || portal.running) {
        return;
    }
    if (solis_networks_first(&networks) < 0) { /* none it may join */
        look.step = LOOK_NO;
        return;
    }
    switch (look.step) {
    case LOOK_NO:
        if (state == SOLIS_WIFI_FAILED && look.asked) {
            look.step = LOOK_HOLD;
            look.since = lv_tick_get();
        } else if (state == SOLIS_WIFI_FAILED) {
            search();
        }
        break;
    case LOOK_HOLD:
        if (lv_tick_elaps(look.since) >= SOLIS_WIFI_HOLD_MS) {
            search();
        }
        break;
    case LOOK_SCAN:
        if (!solis_platform_wifi_scanning()) {
            join_best();
        }
        break;
    case LOOK_JOINING: /* that one failed */
        join_best();
        break;
    case LOOK_WAIT:
        if (woke) {
            look.delay = SOLIS_WIFI_RETRY_MIN_MS;
            search();
        } else if (lv_tick_elaps(look.since) >= look.delay) {
            look.delay = LV_MIN(look.delay * 2, SOLIS_WIFI_RETRY_MAX_MS);
            search();
        }
        break;
    }
}

/* Straight to the last network used, of those it may join by itself: usually
 * it's there. */
static void start_looking(void)
{
    look.step = LOOK_NO;
    look.asked = false;
    look.delay = SOLIS_WIFI_RETRY_MIN_MS;
    look.lit = solis_screen_is_on();
    int first = solis_networks_first(&networks);
    if (first >= 0) {
        join_network(networks.list[first].ssid, NULL);
    }
    if (!look.timer) {
        look.timer = lv_timer_create(look_tick, 250, NULL);
    }
}

bool solis_settings_wifi_looking(void)
{
    return look.step == LOOK_SCAN || look.step == LOOK_JOINING ||
           look.step == LOOK_WAIT;
}

void solis_settings_set_wifi_enabled(bool on)
{
    if (on && !solis_platform_wifi_available()) {
        return;
    }
    wifi_on = on;
    solis_store_set_i32(SOLIS_SETTINGS_NS, "wifi_on", on);
    if (!on) {
        stop_wifi(); /* any join, and the hotspot */
    }
    solis_platform_wifi_enable(on);
    SOLIS_LOGI(TAG, "Wi-Fi %s", on ? "on" : "off");
    if (on) {
        start_looking();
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
        remember(pending.ssid, pending.password);
        SOLIS_LOGI(TAG, "joined and saved %s", pending.ssid);
    } else {
        SOLIS_LOGW(TAG, "couldn't join %s", pending.ssid);
    }
    memset(&pending, 0, sizeof pending); /* don't keep the password around */
    stop_watching_join();
}

static void join_network(const char *ssid, const char *password)
{
    memset(&pending, 0, sizeof pending);
    snprintf(pending.ssid, sizeof pending.ssid, "%s", ssid);
    int known = find_network(ssid);
    if (!password) { /* not saved: try it as an open network */
        password = known >= 0 ? networks.list[known].password : "";
    }
    snprintf(pending.password, sizeof pending.password, "%s", password);
    SOLIS_LOGI(TAG, "joining %s", ssid);
    solis_platform_wifi_connect(pending.ssid, pending.password);
    if (!pending_timer) {
        pending_timer = lv_timer_create(watch_join, 250, NULL);
    }
}

void solis_settings_wifi_join(const char *ssid, const char *password)
{
    if (!wifi_on || !ssid || !ssid[0] || strlen(ssid) > SOLIS_WIFI_SSID_MAX) {
        return;
    }
    look.step = LOOK_NO;
    look.asked = true;
    join_network(ssid, password);
}

void solis_settings_wifi_disconnect(void)
{
    look.step = LOOK_NO;
    look.asked = false;
    stop_watching_join();
    solis_platform_wifi_disconnect();
}

void solis_settings_wifi_forget(const char *ssid)
{
    int at = find_network(ssid);
    if (at < 0) {
        return;
    }
    /* `ssid` may be in the list itself. */
    char name[SOLIS_WIFI_SSID_MAX + 1], current[SOLIS_WIFI_SSID_MAX + 1] = "";
    snprintf(name, sizeof name, "%s", ssid);
    solis_networks_forget(&networks, at);
    save_networks();
    SOLIS_LOGI(TAG, "forgot %s", name);
    solis_wifi_state_t state =
        solis_platform_wifi_state(current, sizeof current);
    bool leaving = state != SOLIS_WIFI_OFF && strcmp(current, name) == 0;
    if (leaving) {
        solis_settings_wifi_disconnect();
    }
    if (solis_networks_first(&networks) >= 0 &&
        (leaving || solis_settings_wifi_looking())) {
        search(); /* the order changed, too */
    }
}

bool solis_settings_wifi_auto_join(const char *ssid)
{
    int at = find_network(ssid);
    return at >= 0 && !networks.list[at].by_hand;
}

void solis_settings_wifi_set_auto_join(const char *ssid, bool on)
{
    int at = find_network(ssid);
    if (at < 0 || networks.list[at].by_hand == !on) {
        return;
    }
    networks.list[at].by_hand = !on;
    save_networks();
    SOLIS_LOGI(TAG, "%s is joined %s", networks.list[at].ssid,
               on ? "by itself" : "by hand");
    char current[SOLIS_WIFI_SSID_MAX + 1] = "";
    solis_wifi_state_t state =
        solis_platform_wifi_state(current, sizeof current);
    if (on) {
        if (state == SOLIS_WIFI_IDLE || state == SOLIS_WIFI_FAILED) {
            search(); /* it may be in range */
        }
    } else if (state == SOLIS_WIFI_CONNECTING && !look.asked &&
               strcmp(current, networks.list[at].ssid) == 0) {
        solis_settings_wifi_disconnect(); /* the watch was joining it */
        if (solis_networks_first(&networks) >= 0) {
            search();
        }
    }
}

bool solis_settings_wifi_forget_all(void)
{
    if (!solis_store_erase(SOLIS_SETTINGS_NS, "wifi_nets")) {
        SOLIS_LOGE(TAG, "couldn't forget the networks");
        return false;
    }
    memset(&networks, 0, sizeof networks);
    memset(&pending, 0, sizeof pending); /* a join under way isn't saved */
    solis_settings_wifi_disconnect();
    SOLIS_LOGI(TAG, "forgot every network");
    return true;
}

/* ---- starting again ---- */

bool solis_settings_reset(void)
{
    static const char *const keep[] = {"wifi_nets", "wifi_on"};
    solis_settings_set_airplane(false); /* and Wi-Fi comes back, if it does */
    bool ok = solis_store_erase_ns(SOLIS_SETTINGS_NS, keep,
                                   sizeof keep / sizeof keep[0]);
    if (zone.timer) {
        lv_timer_delete(zone.timer);
        zone.timer = NULL;
    }
    load();
    solis_updates_set_auto(true); /* kept with the updates, but a setting too */
    SOLIS_LOGI(TAG, "settings %s", ok ? "reset" : "not all reset");
    return ok;
}

bool solis_settings_erase_everything(void)
{
    SOLIS_LOGW(TAG, "erasing everything");
    if (!solis_store_erase_all()) {
        SOLIS_LOGE(TAG, "couldn't erase everything");
        return false;
    }
    solis_platform_restart(); /* at once: nothing may save again before it */
    return true;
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
    if (!solis_platform_portal_start(name, &portal.info)) {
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
