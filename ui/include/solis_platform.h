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

/* The firmware's version, from `git describe` at build time (e.g. "0.1.0-3-g27efee1"). */
const char *solis_platform_version(void);

/* Screen brightness, 1..100 percent. On the board it sets the panel; in the
 * simulator it dims the window. */
void solis_platform_set_brightness(int percent);

/* The local time zone, as a POSIX TZ string ("CET-1CEST,M3.5.0/2,M10.5.0/3").
 * Local time (solis_platform_status, localtime) follows it from then on. */
void solis_platform_set_time_zone(const char *posix_tz);

/* Free and total heap, in KB, for the recents screen. Returns false if unknown. */
bool solis_platform_memory(uint32_t *free_kb, uint32_t *total_kb);

/* Motion, from the accelerometer and gyroscope, in screen axes:
 *   x points right, y points down (as drawn), z points out of the screen at you.
 * Acceleration is in g and includes gravity, so a watch lying face up reads
 * az = +1; tilting its right edge down makes ax negative. Rotation rates are in
 * degrees per second around each axis, right-handed.
 * Returns false if there's no motion sensor. */
typedef struct {
    float ax, ay, az;
    float gx, gy, gz;
} solis_motion_t;

bool solis_platform_motion(solis_motion_t *out);
