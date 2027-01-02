#pragma once

/* A part of every day, such as 22:00 to 07:00: it may cross midnight. Times are
 * minutes since midnight, 0..1439, local. Only the rules: nothing here knows
 * what time it is. */

#include <stdbool.h>
#include <stdint.h>

#define SOLIS_DAY_MINUTES (24 * 60)

typedef struct {
    int from; /* the first minute in it */
    int to;   /* the first one after it. The same as `from`: all day */
} solis_schedule_t;

bool solis_schedule_covers(solis_schedule_t schedule, int minute);
/* How long until it ends, in minutes, 1..1440; 0 if `minute` isn't in it. */
int solis_schedule_left(solis_schedule_t schedule, int minute);

/* In the store, as one integer. Loading anything that isn't one gives
 * `by_default`. */
int32_t solis_schedule_pack(solis_schedule_t schedule);
solis_schedule_t solis_schedule_unpack(int32_t packed,
                                       solis_schedule_t by_default);
