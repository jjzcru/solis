#pragma once

/* The clock chip's seven time registers, to and from seconds since 1970 (UTC).
 * Only the conversion, with nothing of the board in it, so that the simulator
 * tests it (simulator/test_rtc.c). clock_chip.c talks to the chip. */

#include <stdbool.h>
#include <stdint.h>

#define RTC_TIME_REGISTERS 7 /* seconds, minutes, hours, day, weekday, month, year */

/* False if the chip says it lost the time, or what it holds isn't a date. */
bool rtc_time_decode(const uint8_t in[RTC_TIME_REGISTERS], int64_t *epoch);

/* False outside 2000 to 2099, the years the chip can hold. */
bool rtc_time_encode(int64_t epoch, uint8_t out[RTC_TIME_REGISTERS]);
