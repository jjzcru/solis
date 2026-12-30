#include "solis_screen.h"

#include "lvgl.h"
#include "solis_log.h"
#include "solis_platform.h"
#include "solis_settings.h"

#define TAG "screen"
#define CHECK_MS 250

static bool on = true;
static lv_timer_t *timeout_timer;
/* While off: a black cover over everything, on the system layer (above apps,
 * the launcher and its gestures), which also catches the waking tap. */
static lv_obj_t *cover;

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
        lv_obj_invalidate(lv_screen_active()); /* everything, since nothing was recorded */
    }
}

static void delete_cover(void)
{
    if (cover) {
        lv_obj_delete_async(cover); /* async: we may be in one of its events */
        cover = NULL;
    }
}

/* A tap on the black: wake, and ignore the rest of that touch (until the
 * finger lifts), so the tap doesn't also press what's underneath. */
static void on_cover(lv_event_t *e)
{
    lv_indev_wait_release(lv_event_get_indev(e));
    solis_screen_set_on(true);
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
        solis_platform_set_screen_on(false);
        SOLIS_LOGI(TAG, "off");
        return;
    }
    delete_cover();
    pause_drawing(false);
    lv_display_trigger_activity(NULL); /* a full timeout before it goes off again */
    solis_platform_set_screen_on(true);
    SOLIS_LOGI(TAG, "on");
}

bool solis_screen_is_on(void)
{
    return on;
}

static void check_timeout(lv_timer_t *timer)
{
    (void)timer;
    int seconds = solis_settings_screen_timeout();
    if (on && seconds > 0 && lv_display_get_inactive_time(NULL) >= (uint32_t)seconds * 1000) {
        solis_screen_set_on(false);
    }
}

void solis_screen_start(void)
{
    on = true;
    lv_display_trigger_activity(NULL);
    timeout_timer = lv_timer_create(check_timeout, CHECK_MS, NULL);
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
