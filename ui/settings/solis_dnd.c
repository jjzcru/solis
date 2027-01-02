#include "solis_dnd.h"

static bool in_schedule(const solis_dnd_t *dnd, solis_dnd_time_t now)
{
    return dnd->scheduled && now.known &&
           solis_schedule_covers(dnd->schedule, now.minute);
}

/* No schedule lasts over a day: further off, the clock was wrong when it was
 * turned off, and it would stay off for good. */
static bool kept_off(const solis_dnd_t *dnd, solis_dnd_time_t now)
{
    return now.epoch < dnd->off_until &&
           dnd->off_until - now.epoch <= SOLIS_DAY_MINUTES * 60;
}

bool solis_dnd_on(const solis_dnd_t *dnd, solis_dnd_time_t now)
{
    return dnd->by_hand || (in_schedule(dnd, now) && !kept_off(dnd, now));
}

void solis_dnd_switch(solis_dnd_t *dnd, bool on, solis_dnd_time_t now)
{
    bool scheduled = in_schedule(dnd, now);
    dnd->by_hand = on && !scheduled;
    dnd->off_until = 0;
    if (!on && scheduled) {
        int64_t this_minute = now.epoch - now.epoch % 60;
        dnd->off_until =
            this_minute + solis_schedule_left(dnd->schedule, now.minute) * 60;
    }
}
