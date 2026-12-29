#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Everything the UI needs from the hardware goes through here.
 * firmware/ implements it with the real device, simulator/ with stand-ins.
 */

/* Short name of where the UI is running, shown on screen. */
const char *solis_platform_name(void);

/* What the status bar shows. */
typedef struct {
    bool time_valid;     /* false until the clock has been set */
    int hour;            /* local time, 0..23 */
    int minute;          /* 0..59 */
    int battery_percent; /* 0..100, or -1 if unknown (the icon is hidden) */
    bool charging;
    int wifi_level;      /* -1 hidden, 0 disconnected, 1..3 signal bars */
} solis_status_t;

void solis_platform_status(solis_status_t *out);

/* Free and total heap, in KB, for the recents screen. Returns false if unknown. */
bool solis_platform_memory(uint32_t *free_kb, uint32_t *total_kb);
