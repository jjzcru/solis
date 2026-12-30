#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include <SDL2/SDL.h>

#include "lvgl.h"
#include "sim_platform.h"
#include "solis_log.h"
#include "solis_platform.h"

/* solis_log.h: the same format as the board's ESP-IDF logs, coloured the same
 * way, on stderr. The time is milliseconds since the simulator started. */
void solis_log(solis_log_level_t level, const char *tag, const char *format, ...)
{
    static const char letters[] = {'E', 'W', 'I', 'D'};
    static const char *const colours[] = {"\033[0;31m", "\033[0;33m", "\033[0;32m", ""};
    bool colour = isatty(fileno(stderr)) && level != SOLIS_LOG_DEBUG;

    fprintf(stderr, "%s%c (%u) %s: ", colour ? colours[level] : "", letters[level], (unsigned)SDL_GetTicks(), tag);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fprintf(stderr, "%s\n", colour ? "\033[0m" : "");
}

const char *solis_platform_name(void)
{
    return "simulator";
}

const char *solis_platform_version(void)
{
    return SOLIS_SIM_VERSION; /* `git describe` when CMake configured */
}

/* Brightness: a black layer over the window, more opaque as brightness drops.
 * It's on LVGL's system layer, so it stays put when screens change. */
static lv_obj_t *dimmer;

void solis_platform_set_brightness(int percent)
{
    if (!lv_is_initialized()) {
        return;
    }
    if (!dimmer) {
        dimmer = lv_obj_create(lv_layer_sys());
        lv_obj_remove_style_all(dimmer);
        lv_obj_set_size(dimmer, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(dimmer, lv_color_black(), 0);
        lv_obj_remove_flag(dimmer, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_move_background(dimmer); /* under the round bezel */
    }
    percent = percent < 1 ? 1 : percent > 100 ? 100 : percent;
    lv_obj_set_style_bg_opa(dimmer, (lv_opa_t)((100 - percent) * 220 / 100), 0);
}

void solis_platform_set_time_zone(const char *posix_tz)
{
    setenv("TZ", posix_tz, 1);
    tzset();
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

/* ---- motion: the keyboard tilts and spins a pretend watch ----
 *
 *   arrow keys   tilt that edge down (up to 35 degrees; released, it levels out)
 *   Q / E        spin counterclockwise / clockwise
 *   space        a jolt
 *
 * The readings are computed from the pretend watch's angles, the way a real
 * accelerometer (gravity) and gyroscope (rate of turn) would report them. */

#define MAX_TILT_DEG 35.0f
#define TILT_SPEED_DEG_S 140.0f
#define SPIN_DPS 420.0f
#define DEG (3.14159265f / 180.0f)

static const solis_motion_t *override;
static solis_motion_t override_value;

void sim_motion_override(const solis_motion_t *motion)
{
    if (motion) {
        override_value = *motion;
        override = &override_value;
    } else {
        override = NULL;
    }
}

static float approach(float value, float target, float max_step)
{
    if (value < target) {
        return value + max_step < target ? value + max_step : target;
    }
    return value - max_step > target ? value - max_step : target;
}

bool solis_platform_motion(solis_motion_t *out)
{
    if (override) {
        *out = *override;
        return true;
    }

    static float tilt_right; /* degrees; positive = right edge down */
    static float tilt_down;  /* degrees; positive = bottom edge down */
    static uint32_t last_ms;
    static bool was_jolting;

    uint32_t now = SDL_GetTicks();
    float dt = last_ms ? (float)(now - last_ms) / 1000.0f : 0.0f;
    last_ms = now;

    /* Keys only arrive once SDL has a window; the headless tests have none. */
    const Uint8 *keys = SDL_WasInit(SDL_INIT_VIDEO) ? SDL_GetKeyboardState(NULL) : NULL;
    bool left = keys && keys[SDL_SCANCODE_LEFT], right = keys && keys[SDL_SCANCODE_RIGHT];
    bool up = keys && keys[SDL_SCANCODE_UP], down = keys && keys[SDL_SCANCODE_DOWN];

    float target_right = (right - left) * MAX_TILT_DEG;
    float target_down = (down - up) * MAX_TILT_DEG;
    float prev_right = tilt_right, prev_down = tilt_down;
    tilt_right = approach(tilt_right, target_right, TILT_SPEED_DEG_S * dt);
    tilt_down = approach(tilt_down, target_down, TILT_SPEED_DEG_S * dt);

    /* Gravity, as the accelerometer feels it: the reaction pushing up. */
    out->ax = -sinf(tilt_right * DEG);
    out->ay = -sinf(tilt_down * DEG);
    out->az = cosf(tilt_right * DEG) * cosf(tilt_down * DEG);

    /* Rates of turn: right edge going down turns around +y, bottom edge going down around -x. */
    out->gy = dt > 0 ? (tilt_right - prev_right) / dt : 0.0f;
    out->gx = dt > 0 ? -(tilt_down - prev_down) / dt : 0.0f;
    out->gz = keys ? (keys[SDL_SCANCODE_Q] - keys[SDL_SCANCODE_E]) * SPIN_DPS : 0.0f;

    /* Space: one sharp sideways knock per press. */
    bool jolting = keys && keys[SDL_SCANCODE_SPACE];
    if (jolting && !was_jolting) {
        out->ax += 2.5f;
        out->ay -= 1.5f;
    }
    was_jolting = jolting;
    return true;
}
