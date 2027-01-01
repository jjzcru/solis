#include "solis_screen.h"

#include <math.h>

#include "lvgl.h"
#include "solis_log.h"
#include "solis_platform.h"
#include "solis_settings.h"

#define TAG "screen"
#define CHECK_MS 100

/* Raise to wake, from the accelerometer (az: +1 g with the screen facing up).
 * With the arm hanging, the screen faces sideways (az near 0); looking at the
 * watch turns it up. So: the screen faced sideways, then within RAISE_WINDOW_MS
 * it faces up and stays so for RAISE_HOLD_MS. A watch lying on a table faces
 * up all along and never faced sideways, so it doesn't wake by itself. Only
 * the size of x and y is used, not their sign. */
#define FACING_SIDEWAYS_Z 0.35f
#define FACING_UP_Z 0.65f
#define FACING_UP_XY 0.75f
#define RAISE_WINDOW_MS 1500
#define RAISE_HOLD_MS 150

static bool on = true;
static lv_timer_t *timeout_timer;
/* While off: a black cover over everything, on the system layer (above apps,
 * the launcher and its gestures), which also catches the waking tap. */
static lv_obj_t *cover;

static struct {
    bool sideways_seen;
    uint32_t sideways_at;
    uint32_t up_since; /* 0: not facing up */
} raise;

/* Stops drawing by stopping invalidation: changes (an app's animation, the
 * clock) aren't even recorded, so nothing is redrawn. Pausing LVGL's refresh
 * timer wouldn't hold: LVGL resumes it itself on the next change. */
static void pause_drawing(bool pause)
{
    lv_display_t *display = lv_display_get_default();
    if (pause) {
        lv_display_enable_invalidation(display, false);
    } else {
        lv_display_enable_invalidation(display, true);
        lv_obj_invalidate(
            lv_screen_active()); /* everything, since nothing was recorded */
    }
}

static void delete_cover(void)
{
    if (cover) {
        lv_obj_delete_async(cover); /* async: we may be in one of its events */
        cover = NULL;
    }
}

/* A touch on the black: ignore the rest of it (until the finger lifts), so it
 * never presses what's underneath; and wake, if tap to wake is on. */
static void on_cover(lv_event_t *e)
{
    lv_indev_wait_release(lv_event_get_indev(e));
    if (solis_settings_tap_to_wake()) {
        solis_screen_set_on(true);
    }
}

void solis_screen_set_on(bool want)
{
    if (want == on) {
        return;
    }
    on = want;
    if (!on) {
        cover = lv_obj_create(lv_layer_sys());
        lv_obj_remove_style_all(cover);
        lv_obj_set_size(cover, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(cover, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
        lv_obj_add_flag(cover, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(cover, on_cover, LV_EVENT_PRESSED, NULL);
        lv_obj_move_foreground(cover);
        /* Draw the black once, then stop drawing. On the board the light goes
         * off too; in the simulator the black is what shows. */
        lv_refr_now(NULL);
        pause_drawing(true);
        raise.sideways_seen = false; /* only a raise from now on counts */
        raise.up_since = 0;
        solis_platform_set_screen_on(false);
        SOLIS_LOGI(TAG, "off");
        return;
    }
    delete_cover();
    pause_drawing(false);
    lv_display_trigger_activity(
        NULL); /* a full timeout before it goes off again */
    solis_platform_set_screen_on(true);
    SOLIS_LOGI(TAG, "on");
}

bool solis_screen_is_on(void)
{
    return on;
}

/* While off: has the watch been raised? */
static bool raised(void)
{
    solis_motion_t m;
    if (!solis_platform_motion(&m)) {
        return false;
    }
    uint32_t now = lv_tick_get();
    if (m.az < FACING_SIDEWAYS_Z) {
        raise.sideways_seen = true;
        raise.sideways_at = now;
        raise.up_since = 0;
        return false;
    }
    if (m.az < FACING_UP_Z || fabsf(m.ax) > FACING_UP_XY ||
        fabsf(m.ay) > FACING_UP_XY) {
        raise.up_since = 0;
        return false;
    }
    if (!raise.up_since) {
        raise.up_since = now ? now : 1;
    }
    return raise.sideways_seen &&
           lv_tick_diff(now, raise.sideways_at) <= RAISE_WINDOW_MS &&
           lv_tick_elaps(raise.up_since) >= RAISE_HOLD_MS;
}

static void check(lv_timer_t *timer)
{
    (void)timer;
    if (on) {
        int seconds = solis_settings_screen_timeout_now();
        if (seconds > 0 &&
            lv_display_get_inactive_time(NULL) >= (uint32_t)seconds * 1000) {
            solis_screen_set_on(false);
        }
    } else if (solis_settings_raise_to_wake() && raised()) {
        SOLIS_LOGI(TAG, "raised");
        solis_screen_set_on(true);
    }
}

void solis_screen_start(void)
{
    on = true;
    lv_display_trigger_activity(NULL);
    timeout_timer = lv_timer_create(check, CHECK_MS, NULL);
}

void solis_screen_stop(void)
{
    if (timeout_timer) {
        lv_timer_delete(timeout_timer);
        timeout_timer = NULL;
    }
    if (!on) {
        on = true;
        pause_drawing(false);
        solis_platform_set_screen_on(true);
    }
    delete_cover();
}
