/* The clock chip's time registers (firmware/main/rtc_time.c), without a chip. */
#include <stdio.h>
#include <string.h>

#include "../firmware/main/rtc_time.h"

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);            \
            return 1;                                                          \
        }                                                                      \
    } while (0)

/* 2026-12-31 21:41:05 UTC, a Thursday. */
#define NEW_YEARS_EVE 1798753265
static const uint8_t new_years_eve[RTC_TIME_REGISTERS] = {
    0x05, 0x41, 0x21, 0x31, 4, 0x12, 0x26};

static int test_known_date(void)
{
    uint8_t out[RTC_TIME_REGISTERS];
    int64_t epoch;
    CHECK(rtc_time_encode(NEW_YEARS_EVE, out));
    CHECK(memcmp(out, new_years_eve, sizeof out) == 0);
    CHECK(rtc_time_decode(new_years_eve, &epoch) && epoch == NEW_YEARS_EVE);
    return 0;
}

/* Every day the chip can hold comes back as it went in: leap years, month
 * ends. */
static int test_every_day(void)
{
    const int64_t first = 946684800; /* 2000-01-01 */
    for (int day = 0; day < 36525; day++) {
        uint8_t out[RTC_TIME_REGISTERS];
        int64_t in = first + (int64_t)day * 86400 + day, back;
        CHECK(rtc_time_encode(in, out));
        CHECK(rtc_time_decode(out, &back) && back == in);
    }
    uint8_t out[RTC_TIME_REGISTERS];
    CHECK(!rtc_time_encode(first - 1, out));
    CHECK(!rtc_time_encode(4102444800, out)); /* 2100-01-01 */
    return 0;
}

static int test_refuses_nonsense(void)
{
    static const struct {
        int reg;
        uint8_t value;
    } bad[] = {
        {0, 0x85}, /* the chip says it lost the time */
        {0, 0x60}, {1, 0x60}, {2, 0x24}, {3, 0x00}, {3, 0x32},
        {5, 0x00}, {5, 0x13}, {1, 0x0A}, /* not decimal digits */
        {5, 0x11}, /* November 31st */
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        uint8_t in[RTC_TIME_REGISTERS];
        memcpy(in, new_years_eve, sizeof in);
        in[bad[i].reg] = bad[i].value;
        int64_t epoch = 123;
        CHECK(!rtc_time_decode(in, &epoch) && epoch == 123);
    }
    /* Bits the chip doesn't use are ignored. */
    uint8_t in[RTC_TIME_REGISTERS];
    memcpy(in, new_years_eve, sizeof in);
    in[2] |= 0xC0;
    in[5] |= 0xE0;
    int64_t epoch;
    CHECK(rtc_time_decode(in, &epoch) && epoch == NEW_YEARS_EVE);
    return 0;
}

int main(void)
{
    if (test_known_date() || test_every_day() || test_refuses_nonsense()) {
        return 1;
    }
    puts("ok");
    return 0;
}
