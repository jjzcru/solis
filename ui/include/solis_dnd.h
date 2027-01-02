#pragma once

/* When Do Not Disturb is on: by hand, or during its schedule. Only the rules;
 * solis_settings.h keeps it, and has the time. */

#include <stdbool.h>
#include <stdint.h>

#include "solis_schedule.h"

typedef struct {
    bool by_hand;   /* on until it's turned off */
    bool scheduled; /* and every day, during `schedule` */
    solis_schedule_t schedule;
    /* Turned off by hand during the schedule: it stays off until this one is
     * over, in seconds since 1970. */
    int64_t off_until;
} solis_dnd_t;

typedef struct {
    bool known; /* false: the clock isn't set, and the schedule does nothing */
    int64_t epoch;
    int minute; /* local, since midnight */
} solis_dnd_time_t;

bool solis_dnd_on(const solis_dnd_t *dnd, solis_dnd_time_t now);
/* Turns it on or off by hand. During the schedule, on is back to the schedule,
 * which then ends it. */
void solis_dnd_switch(solis_dnd_t *dnd, bool on, solis_dnd_time_t now);
