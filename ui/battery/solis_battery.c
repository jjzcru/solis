#include "solis_battery.h"

#include <string.h>

#include "lvgl.h"
#include "solis_battery_alert.h"
#include "solis_battery_charging.h"
#include "solis_log.h"
#include "solis_platform.h"
#include "solis_settings.h"
#include "solis_store.h"

#define TAG "battery"
#define CHECK_MS 500 /* soon enough for the chime to answer the cable */
#define SLOT_MS (SOLIS_BATTERY_SLOT_S * 1000u)
#define SLOTS_PER_HOUR (3600 / SOLIS_BATTERY_SLOT_S)
#define SLOTS SOLIS_BATTERY_LEVELS

/* A quarter of an hour. Both flags 0: nothing known. */
typedef struct {
    uint8_t used; /* percent, off the charger */
    uint8_t on_battery, on_charger;
    uint8_t percent; /* the last level */
} slot_t;

/* As stored. */
typedef struct {
    int64_t epoch; /* when the newest slot began */
    slot_t slots[SLOTS];
} saved_history_t;

typedef struct {
    int64_t epoch; /* when it was unplugged; 0 if the clock wasn't set */
    int32_t from, to;
} saved_charge_t;

static lv_timer_t *timer;
static uint32_t last_tick;
static uint64_t uptime_ms; /* lv_tick wraps after 49 days; this doesn't */
static uint32_t slot_ms;   /* how far into the newest slot we are */
static slot_t slots[SLOTS];
static int lowest; /* level since unplugged; -1 before the first reading */
static int charged_to; /* level while plugged in; -1 when it isn't */
static uint32_t revision;
static bool restored; /* the saved history was merged in, or there's none */

static struct {
    bool known;
    bool since_start; /* unplugged at `at_ms`, so its age needs no clock */
    uint64_t at_ms;
    saved_charge_t saved;
} last;

static struct {
    bool active;
    int from, now;
} charge;

/* ---- saving ---- */

static void save_history(void)
{
    int64_t now;
    /* Without the time it couldn't be placed later, and it would replace one
     * that can. */
    if (!restored || !solis_platform_clock(&now)) {
        return;
    }
    saved_history_t saved;
    memset(&saved, 0, sizeof saved);
    saved.epoch = now - slot_ms / 1000;
    memcpy(saved.slots, slots, sizeof slots);
    if (!solis_store_set_blob(SOLIS_BATTERY_NS, "history", &saved,
                              sizeof saved)) {
        SOLIS_LOGE(TAG, "couldn't save the history");
    }
}

static void save_charge(void)
{
    if (!solis_store_set_blob(SOLIS_BATTERY_NS, "charge", &last.saved,
                              sizeof last.saved)) {
        SOLIS_LOGE(TAG, "couldn't save the last charge");
    }
}

/* Once the clock is set: puts the saved history where it belongs, behind what
 * was recorded since startup. */
static void restore_history(int64_t now)
{
    restored = true;
    saved_history_t saved;
    size_t size = sizeof saved;
    if (!solis_store_get_blob(SOLIS_BATTERY_NS, "history", &saved, &size) ||
        size != sizeof saved) {
        return;
    }
    int64_t elapsed = now - slot_ms / 1000 - saved.epoch;
    if (elapsed < 0) {
        return; /* from the future: the clock was wrong, then or now */
    }
    int64_t shift = (elapsed + SOLIS_BATTERY_SLOT_S / 2) / SOLIS_BATTERY_SLOT_S;
    for (int64_t i = shift; i < SLOTS; i++) {
        slot_t *slot = &slots[i - shift];
        if (!slot->on_battery && !slot->on_charger) {
            *slot = saved.slots[i];
        }
    }
    revision++;
}

/* ---- watching ---- */

/* Records the level in the newest slot, and adds what was used since the last
 * look. Only a new lowest level counts: the gauge can waver between two values,
 * and each dip would add up. */
static void follow_use(const solis_status_t *status)
{
    slot_t *slot = &slots[SLOTS - 1];
    slot_t was = *slot;
    slot->percent = (uint8_t)status->battery_percent;
    int percent = status->battery_percent;
    if (status->plugged) {
        slot->on_charger = 1;
        lowest = percent;
    } else {
        slot->on_battery = 1;
        if (lowest < 0) {
            lowest = percent;
        } else if (percent < lowest) {
            slot->used = (uint8_t)LV_MIN(slot->used + lowest - percent, 100);
            lowest = percent;
        }
    }
    if (memcmp(&was, slot, sizeof was) != 0) {
        revision++;
    }
}

/* Follows a charge from the first moment of charging until the cable is out:
 * a full battery stops charging, but the charge isn't over. */
static void follow_charge(const solis_status_t *status)
{
    int percent = status->battery_percent;
    if (status->plugged) {
        if (!charge.active && status->charging) {
            charge.active = true;
            charge.from = percent;
            solis_store_set_i32(SOLIS_BATTERY_NS, "from", percent);
        }
        charge.now = percent;
        return;
    }
    if (!charge.active) {
        return;
    }
    charge.active = false;
    solis_store_erase(SOLIS_BATTERY_NS, "from");
    if (charge.now <= charge.from) {
        return; /* plugged in for a moment: not worth replacing the last one */
    }
    last = (typeof(last)){.known = true,
                          .since_start = true,
                          .at_ms = uptime_ms,
                          .saved = {.from = charge.from, .to = charge.now}};
    int64_t now;
    if (solis_platform_clock(&now)) {
        last.saved.epoch = now;
    }
    save_charge();
    SOLIS_LOGI(TAG, "charged from %d%% to %d%%", charge.from, charge.now);
}

/* The charging screen when the cable goes in, and the end of Low Power Mode.
 * And the alert, on the way down past each of these levels. Before follow_use,
 * which moves `lowest`: so once each, however the gauge wavers, and not for a
 * level the watch was already under when it started or was unplugged. */
static void follow_low(const solis_status_t *status)
{
    static const int levels[] = {10, 20};
    int percent = status->battery_percent;
    if (status->plugged) {
        solis_battery_alert_close();
        if (charged_to < 0 && lowest >= 0) { /* it was off the cable before */
            solis_battery_charging_show(percent);
            solis_platform_play(SOLIS_SOUND_CHARGING); /* silent if muted */
        }
        if (charged_to >= 0 && charged_to < SOLIS_LOW_POWER_END &&
            percent >= SOLIS_LOW_POWER_END && solis_settings_low_power()) {
            solis_settings_set_low_power(false);
        }
        charged_to = percent;
        return;
    }
    if (charged_to >= 0) {
        solis_battery_charging_close();
    }
    charged_to = -1;
    for (size_t i = 0; i < sizeof levels / sizeof levels[0]; i++) {
        if (lowest > levels[i] && percent <= levels[i]) {
            solis_battery_alert_show(percent);
            return;
        }
    }
}

static void check(lv_timer_t *t)
{
    (void)t;
    uint32_t elapsed = lv_tick_elaps(last_tick);
    last_tick += elapsed;
    uptime_ms += elapsed;
    slot_ms += elapsed;
    bool moved = false;
    while (slot_ms >= SLOT_MS) {
        slot_ms -= SLOT_MS;
        memmove(&slots[0], &slots[1], sizeof slots - sizeof slots[0]);
        slots[SLOTS - 1] = (slot_t){0};
        moved = true;
    }

    int64_t now;
    if (solis_platform_clock(&now)) {
        if (!restored) {
            restore_history(now);
        }
        if (last.since_start && !last.saved.epoch) {
            last.saved.epoch = now - (int64_t)((uptime_ms - last.at_ms) / 1000);
            save_charge();
        }
    }

    solis_status_t status;
    solis_platform_status(&status);
    if (status.battery_percent >= 0) { /* else no battery, or a failed read */
        follow_low(&status);
        follow_use(&status);
        follow_charge(&status);
    }
    if (moved) {
        revision++;
        save_history();
    }
}

void solis_battery_start(void)
{
    last_tick = lv_tick_get();
    uptime_ms = slot_ms = 0;
    restored = false;
    memset(slots, 0, sizeof slots);
    lowest = charged_to = -1;
    last = (typeof(last)){0};
    size_t size = sizeof last.saved;
    last.known =
        solis_store_get_blob(SOLIS_BATTERY_NS, "charge", &last.saved, &size) &&
        size == sizeof last.saved;

    /* Restarted in the middle of a charge: carry on with it. If the cable came
     * out meanwhile, when and at what level isn't known, so it's dropped. */
    charge = (typeof(charge)){0};
    int32_t from;
    if (solis_store_get_i32(SOLIS_BATTERY_NS, "from", &from)) {
        solis_status_t status;
        solis_platform_status(&status);
        if (status.plugged && status.battery_percent >= 0) {
            charge.active = true;
            charge.from = LV_MIN((int)from, status.battery_percent);
        } else {
            solis_store_erase(SOLIS_BATTERY_NS, "from");
        }
    }
    check(NULL);
    timer = lv_timer_create(check, CHECK_MS, NULL);
}

void solis_battery_stop(void)
{
    if (timer) {
        lv_timer_delete(timer);
        timer = NULL;
        save_history();
    }
    solis_battery_alert_close();
    solis_battery_charging_close();
}

void solis_battery_save(void)
{
    save_history();
}

/* ---- reading ---- */

void solis_battery_hours(solis_battery_hour_t out[SOLIS_BATTERY_HOURS])
{
    memset(out, 0, SOLIS_BATTERY_HOURS * sizeof out[0]);
    for (int i = 0; i < SLOTS; i++) {
        solis_battery_hour_t *hour = &out[i / SLOTS_PER_HOUR];
        hour->used += slots[i].used;
        hour->on_battery |= slots[i].on_battery;
        hour->on_charger |= slots[i].on_charger;
    }
}

void solis_battery_levels(solis_battery_level_t out[SOLIS_BATTERY_LEVELS])
{
    for (int i = 0; i < SLOTS; i++) {
        bool known = slots[i].on_battery || slots[i].on_charger;
        out[i] = (solis_battery_level_t){
            .percent = known ? slots[i].percent : -1,
            .on_charger = slots[i].on_charger,
        };
    }
}

int32_t solis_battery_left(void)
{
    int used = 0;
    int32_t seconds = 0;
    for (int i = 0; i < SLOTS; i++) {
        if (slots[i].on_battery && !slots[i].on_charger) {
            used += slots[i].used;
            seconds += i == SLOTS - 1 ? solis_battery_slot_age()
                                      : SOLIS_BATTERY_SLOT_S;
        }
    }
    solis_status_t status;
    solis_platform_status(&status);
    if (status.battery_percent < 0 || status.plugged ||
        used < SOLIS_BATTERY_LEFT_MIN_USED ||
        seconds < SOLIS_BATTERY_LEFT_MIN_S) {
        return -1;
    }
    return (int32_t)((int64_t)seconds * status.battery_percent / used);
}

int32_t solis_battery_slot_age(void)
{
    return (int32_t)(slot_ms / 1000);
}

uint32_t solis_battery_revision(void)
{
    return revision;
}

bool solis_battery_last_charge(solis_battery_charge_t *out)
{
    if (!last.known) {
        return false;
    }
    *out = (solis_battery_charge_t){
        .from = (int)last.saved.from, .to = (int)last.saved.to, .age_s = -1};
    int64_t now;
    if (last.since_start) {
        out->age_s = (int32_t)((uptime_ms - last.at_ms) / 1000);
    } else if (last.saved.epoch && solis_platform_clock(&now) &&
               now >= last.saved.epoch) {
        out->age_s = (int32_t)(now - last.saved.epoch);
    }
    return true;
}
