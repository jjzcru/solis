#include "solis_schedule.h"

static bool valid(int minute)
{
    return minute >= 0 && minute < SOLIS_DAY_MINUTES;
}

int solis_schedule_left(solis_schedule_t s, int minute)
{
    /* Both counted from its start, so midnight makes no difference. */
    int length = (s.to - s.from + SOLIS_DAY_MINUTES) % SOLIS_DAY_MINUTES;
    int gone = (minute - s.from + SOLIS_DAY_MINUTES) % SOLIS_DAY_MINUTES;
    if (length == 0) {
        length = SOLIS_DAY_MINUTES;
    }
    return gone < length ? length - gone : 0;
}

bool solis_schedule_covers(solis_schedule_t s, int minute)
{
    return solis_schedule_left(s, minute) > 0;
}

int32_t solis_schedule_pack(solis_schedule_t s)
{
    return s.from * SOLIS_DAY_MINUTES + s.to;
}

solis_schedule_t solis_schedule_unpack(int32_t packed,
                                       solis_schedule_t by_default)
{
    solis_schedule_t s = {.from = packed / SOLIS_DAY_MINUTES,
                          .to = packed % SOLIS_DAY_MINUTES};
    return packed >= 0 && valid(s.from) && valid(s.to) ? s : by_default;
}
