/* When Do Not Disturb is on (solis_dnd.h). */
#include <stdio.h>

#include "solis_dnd.h"

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);            \
            return 1;                                                          \
        }                                                                      \
    } while (0)

#define DAY0 ((int64_t)20000 * 86400) /* midnight, some day */

/* Hours and minutes since that midnight; over 24 is the day after. */
static solis_dnd_time_t at(int hour, int minute)
{
    return (solis_dnd_time_t){.known = true,
                              .epoch = DAY0 + (hour * 60 + minute) * 60 + 25,
                              .minute = (hour * 60 + minute) % (24 * 60)};
}

static const solis_dnd_t nightly = {.scheduled = true,
                                    .schedule = {22 * 60, 7 * 60}};

static int test_by_hand(void)
{
    solis_dnd_t dnd = {.schedule = nightly.schedule};
    CHECK(!solis_dnd_on(&dnd, at(23, 0))); /* the schedule isn't on */
    solis_dnd_switch(&dnd, true, at(12, 0));
    CHECK(solis_dnd_on(&dnd, at(12, 0)) && solis_dnd_on(&dnd, at(90, 0)));
    solis_dnd_switch(&dnd, false, at(90, 0));
    CHECK(!solis_dnd_on(&dnd, at(90, 0)));
    /* It needs no clock. */
    const solis_dnd_time_t unknown = {.epoch = 50};
    solis_dnd_switch(&dnd, true, unknown);
    CHECK(solis_dnd_on(&dnd, unknown));
    return 0;
}

static int test_schedule(void)
{
    solis_dnd_t dnd = nightly;
    CHECK(!solis_dnd_on(&dnd, at(21, 59)) && solis_dnd_on(&dnd, at(22, 0)));
    CHECK(solis_dnd_on(&dnd, at(24, 0)) && solis_dnd_on(&dnd, at(30, 59)));
    CHECK(!solis_dnd_on(&dnd, at(31, 0)));
    /* Without a clock it does nothing, whatever the time seems to be. */
    solis_dnd_time_t lost = at(23, 0);
    lost.known = false;
    CHECK(!solis_dnd_on(&dnd, lost));
    return 0;
}

static int test_off_for_tonight(void)
{
    solis_dnd_t dnd = nightly;
    solis_dnd_switch(&dnd, false, at(23, 30));
    CHECK(!solis_dnd_on(&dnd, at(23, 30)) && !solis_dnd_on(&dnd, at(30, 59)));
    CHECK(!solis_dnd_on(&dnd, at(31, 0)));
    CHECK(solis_dnd_on(&dnd, at(46, 0))); /* the next night */
    /* On again the same night: the schedule takes it from there. */
    dnd = nightly;
    solis_dnd_switch(&dnd, false, at(23, 30));
    solis_dnd_switch(&dnd, true, at(23, 40));
    CHECK(solis_dnd_on(&dnd, at(23, 40)) && !solis_dnd_on(&dnd, at(31, 0)));
    /* All day, every day: off until the same time tomorrow at most. */
    dnd.schedule = (solis_schedule_t){8 * 60, 8 * 60};
    solis_dnd_switch(&dnd, false, at(8, 0));
    CHECK(!solis_dnd_on(&dnd, at(31, 59)) && solis_dnd_on(&dnd, at(32, 0)));
    solis_dnd_time_t sharp = at(32, 0); /* to the second */
    sharp.epoch -= sharp.epoch % 60;
    CHECK(solis_dnd_on(&dnd, sharp));
    /* The clock was years ahead when it was turned off, and is right now. */
    dnd = nightly;
    solis_dnd_switch(&dnd, false, at(24 * 900 + 23, 0));
    CHECK(solis_dnd_on(&dnd, at(23, 0)));
    return 0;
}

static int test_both(void)
{
    /* Turned on by hand before the schedule: it goes on after it. */
    solis_dnd_t dnd = nightly;
    solis_dnd_switch(&dnd, true, at(20, 0));
    CHECK(solis_dnd_on(&dnd, at(21, 0)) && solis_dnd_on(&dnd, at(23, 0)) &&
          solis_dnd_on(&dnd, at(32, 0)));
    /* Turned off during it: both are. */
    solis_dnd_switch(&dnd, false, at(23, 0));
    CHECK(!solis_dnd_on(&dnd, at(23, 0)) && !solis_dnd_on(&dnd, at(32, 0)));
    return 0;
}

int main(void)
{
    if (test_by_hand() || test_schedule() || test_off_for_tonight() ||
        test_both()) {
        return 1;
    }
    puts("ok");
    return 0;
}
