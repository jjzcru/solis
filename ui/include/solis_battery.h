#pragma once

/*
 * The battery over time, for Settings -> Battery: how much was used in each of
 * the last 8 hours, and the last charge. Watches solis_platform_status once a second,
 * with the screen off too.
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

/* With neither on_battery nor on_charger, nothing is known about the hour: the
 * watch was off, or hadn't started recording. */
typedef struct {
    int used; /* percent used while off the charger */
    bool
        on_battery; /* some of it was off the charger, so `used` means something */
    bool on_charger; /* some of it was plugged in */
} solis_battery_hour_t;

typedef struct {
    int from, to;  /* percent, when it started and when it was unplugged */
    int32_t age_s; /* since it was unplugged; -1 while the clock isn't set */
} solis_battery_charge_t;

void solis_battery_start(void);
void solis_battery_stop(void);

/* The last SOLIS_BATTERY_HOURS hours, oldest first; the last one ends now. */
void solis_battery_hours(solis_battery_hour_t out[SOLIS_BATTERY_HOURS]);
/* Goes up whenever the hours change. */
uint32_t solis_battery_revision(void);
/* The last charge that added something and ended; false if none yet. */
bool solis_battery_last_charge(solis_battery_charge_t *out);
