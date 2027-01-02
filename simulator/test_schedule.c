/* A part of every day (solis_schedule.h). */
#include <stdio.h>

#include "solis_schedule.h"

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);            \
            return 1;                                                          \
        }                                                                      \
    } while (0)

#define AT(hour, minute) ((hour) * 60 + (minute))

static int minutes_in(solis_schedule_t s)
{
    int n = 0;
    for (int m = 0; m < SOLIS_DAY_MINUTES; m++) {
        n += solis_schedule_covers(s, m);
    }
    return n;
}

static int test_within_a_day(void)
{
    const solis_schedule_t s = {AT(9, 0), AT(17, 30)};
    CHECK(!solis_schedule_covers(s, AT(8, 59)));
    CHECK(solis_schedule_covers(s, AT(9, 0)));
    CHECK(solis_schedule_covers(s, AT(17, 29)));
    CHECK(!solis_schedule_covers(s, AT(17, 30)));
    CHECK(minutes_in(s) == AT(8, 30));
    CHECK(solis_schedule_left(s, AT(9, 0)) == AT(8, 30));
    CHECK(solis_schedule_left(s, AT(17, 29)) == 1);
    CHECK(solis_schedule_left(s, AT(17, 30)) == 0);
    return 0;
}

static int test_across_midnight(void)
{
    const solis_schedule_t s = {AT(22, 0), AT(7, 0)};
    CHECK(!solis_schedule_covers(s, AT(21, 59)));
    CHECK(solis_schedule_covers(s, AT(22, 0)));
    CHECK(solis_schedule_covers(s, AT(23, 59)));
    CHECK(solis_schedule_covers(s, 0));
    CHECK(solis_schedule_covers(s, AT(6, 59)));
    CHECK(!solis_schedule_covers(s, AT(7, 0)));
    CHECK(minutes_in(s) == AT(9, 0));
    CHECK(solis_schedule_left(s, AT(23, 0)) == AT(8, 0));
    CHECK(solis_schedule_left(s, AT(6, 0)) == AT(1, 0));
    /* Ending, or starting, at midnight itself. */
    CHECK(minutes_in((solis_schedule_t){AT(22, 0), 0}) == AT(2, 0));
    CHECK(minutes_in((solis_schedule_t){0, AT(7, 0)}) == AT(7, 0));
    return 0;
}

static int test_all_day(void)
{
    const solis_schedule_t s = {AT(8, 0), AT(8, 0)};
    CHECK(minutes_in(s) == SOLIS_DAY_MINUTES);
    CHECK(solis_schedule_left(s, AT(8, 0)) == SOLIS_DAY_MINUTES);
    CHECK(solis_schedule_left(s, AT(7, 59)) == 1);
    return 0;
}

static int test_saved(void)
{
    const solis_schedule_t none = {1, 2};
    for (int from = 0; from < SOLIS_DAY_MINUTES; from += 7) {
        for (int to = 0; to < SOLIS_DAY_MINUTES; to += 13) {
            solis_schedule_t s = solis_schedule_unpack(
                solis_schedule_pack((solis_schedule_t){from, to}), none);
            CHECK(s.from == from && s.to == to);
        }
    }
    const solis_schedule_t last = {1439, 1439};
    CHECK(solis_schedule_unpack(solis_schedule_pack(last), none).to == 1439);
    /* Anything else is refused. */
    CHECK(solis_schedule_unpack(-1, none).from == 1);
    CHECK(solis_schedule_unpack(solis_schedule_pack(last) + 1, none).from == 1);
    CHECK(solis_schedule_unpack(INT32_MAX, none).to == 2);
    return 0;
}

int main(void)
{
    if (test_within_a_day() || test_across_midnight() || test_all_day() ||
        test_saved()) {
        return 1;
    }
    puts("ok");
    return 0;
}
