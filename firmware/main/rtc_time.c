#include "rtc_time.h"

#define LOST_TIME 0x80 /* in the seconds: the oscillator stopped */
#define DAY 86400
#define EPOCH_2000 946684800 /* 2000-01-01, a Saturday */

/* Every fourth year: true for all of 2000 to 2099. */
static int days_in(int month, int year)
{
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30,
                                   31, 31, 30, 31, 30, 31};
    return days[month - 1] + (month == 2 && year % 4 == 0);
}

/* Two decimal digits in one byte. -1 if they aren't, or are out of range. */
static int from_bcd(uint8_t value, int min, int max)
{
    int n = (value >> 4) * 10 + (value & 0x0F);
    return (value & 0x0F) > 9 || n < min || n > max ? -1 : n;
}

static uint8_t to_bcd(int n)
{
    return (uint8_t)(n / 10 << 4 | n % 10);
}

bool rtc_time_decode(const uint8_t in[RTC_TIME_REGISTERS], int64_t *epoch)
{
    if (in[0] & LOST_TIME) {
        return false;
    }
    /* The masks drop bits the chip doesn't use. */
    int second = from_bcd(in[0] & 0x7F, 0, 59);
    int minute = from_bcd(in[1] & 0x7F, 0, 59);
    int hour = from_bcd(in[2] & 0x3F, 0, 23);
    int day = from_bcd(in[3] & 0x3F, 1, 31);
    int month = from_bcd(in[5] & 0x1F, 1, 12);
    int year = from_bcd(in[6], 0, 99);
    if (second < 0 || minute < 0 || hour < 0 || day < 0 || month < 0 ||
        year < 0 || day > days_in(month, year)) {
        return false;
    }
    int days = year * 365 + (year + 3) / 4 + day - 1;
    for (int m = 1; m < month; m++) {
        days += days_in(m, year);
    }
    *epoch = EPOCH_2000 + (int64_t)days * DAY + hour * 3600 + minute * 60 +
             second;
    return true;
}

bool rtc_time_encode(int64_t epoch, uint8_t out[RTC_TIME_REGISTERS])
{
    const int64_t end = EPOCH_2000 + (int64_t)36525 * DAY; /* 2100-01-01 */
    if (epoch < EPOCH_2000 || epoch >= end) {
        return false;
    }
    int days = (int)((epoch - EPOCH_2000) / DAY);
    int seconds = (int)((epoch - EPOCH_2000) % DAY);
    int weekday = (days + 6) % 7; /* 0: Sunday */
    int year = 0, month = 1;
    while (days >= 365 + (year % 4 == 0)) {
        days -= 365 + (year % 4 == 0);
        year++;
    }
    while (days >= days_in(month, year)) {
        days -= days_in(month, year);
        month++;
    }
    out[0] = to_bcd(seconds % 60);
    out[1] = to_bcd(seconds / 60 % 60);
    out[2] = to_bcd(seconds / 3600);
    out[3] = to_bcd(days + 1);
    out[4] = (uint8_t)weekday;
    out[5] = to_bcd(month);
    out[6] = to_bcd(year);
    return true;
}
