#include <time.h>

#include "solis_platform.h"

const char *solis_platform_name(void)
{
    return "simulator";
}

void solis_platform_status(solis_status_t *out)
{
    time_t now = time(NULL);
    struct tm local;
    localtime_r(&now, &local);
    out->time_valid = true;
    out->hour = local.tm_hour;
    out->minute = local.tm_min;
    out->battery_percent = 80;
    out->charging = false;
    out->wifi_level = 3;
}

bool solis_platform_memory(uint32_t *free_kb, uint32_t *total_kb)
{
    (void)free_kb;
    (void)total_kb;
    return false; /* the Mac's memory says nothing about the board's */
}
