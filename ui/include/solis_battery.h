#pragma once

/*
 * The battery over time, for Settings -> Battery: the level and how much was
 * used across the last 8 hours, and the last charge. Watches
 * solis_platform_status once a second, with the screen off too. Also shows the
 * low battery alert at 20% and 10%, and ends Low Power Mode once charged.
 *
 * Time is counted from startup, so it works before the clock is set (the board
 * has no clock that survives a power cut: SNTP sets it). What's saved carries
 * the real time, so after a restart the history from before is put back, with
 * its gap, once the clock is set.
 *
 *   history       every 15 minutes         "battery"/"history"
 *   last charge   when the cable comes out "battery"/"charge"
 *   a charge under way: its first level    "battery"/"from"
 *
 * Started and stopped by solis_ui_init / solis_ui_deinit.
 */

#include <stdbool.h>
#include <stdint.h>

#define SOLIS_BATTERY_NS "battery"
#define SOLIS_BATTERY_HOURS 8
/* Recorded in quarters of an hour, so the hours, which count back from now,
 * move along every 15 minutes. */
#define SOLIS_BATTERY_SLOT_S (15 * 60)
#define SOLIS_BATTERY_LEVELS (SOLIS_BATTERY_HOURS * 3600 / SOLIS_BATTERY_SLOT_S)

/* With neither on_battery nor on_charger, nothing is known about the hour: the
 * watch was off, or hadn't started recording. */
typedef struct {
    int used; /* percent used while off the charger */
    bool
        on_battery; /* some of it was off the charger, so `used` means something */
    bool on_charger; /* some of it was plugged in */
} solis_battery_hour_t;

/* A quarter of an hour. */
typedef struct {
    int percent;     /* the last level in it; -1 if nothing is known */
    bool on_charger; /* some of it was plugged in */
} solis_battery_level_t;

typedef struct {
    int from, to;  /* percent, when it started and when it was unplugged */
    int32_t age_s; /* since it was unplugged; -1 while the clock isn't set */
} solis_battery_charge_t;

void solis_battery_start(void);
void solis_battery_stop(void);

/* The last SOLIS_BATTERY_HOURS hours, oldest first; the last one ends now. */
void solis_battery_hours(solis_battery_hour_t out[SOLIS_BATTERY_HOURS]);
/* The level across the same hours, oldest first; the last one is now. */
void solis_battery_levels(solis_battery_level_t out[SOLIS_BATTERY_LEVELS]);
/* How long the battery would last, in seconds, used as it was over the last 8
 * hours; -1 while plugged in, or until there's enough to go by. Quarters of an
 * hour with any charging in them don't count. */
#define SOLIS_BATTERY_LEFT_MIN_S (30 * 60)
#define SOLIS_BATTERY_LEFT_MIN_USED 3 /* percent */
int32_t solis_battery_left(void);
/* Saves the history now, before the power goes. */
void solis_battery_save(void);
/* How long ago the newest quarter of an hour began, in seconds: the others are
 * SOLIS_BATTERY_SLOT_S each before it. */
int32_t solis_battery_slot_age(void);
/* Goes up whenever the hours or the levels change. */
uint32_t solis_battery_revision(void);
/* The last charge that added something and ended; false if none yet. */
bool solis_battery_last_charge(solis_battery_charge_t *out);
