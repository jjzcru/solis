/* The original tap counter, as an app. The BOOT button counts too: click to
 * add one, hold to reset.
 *
 * The count is saved in the store (solis_store.h) as "counter"/"taps", so it
 * survives closing the app and rebooting, and other apps can read it: Face
 * shows it. It's saved when the app goes to the background or closes, not on
 * every tap, to spare the flash. */
#include "solis_app.h"
#include "solis_log.h"
#include "solis_store.h"

#define STORE_NS "counter" /* the app's id: its namespace in the store */
#define STORE_KEY "taps"
#define TAG "counter" /* the name shown in each log line */

static int32_t taps;
static lv_obj_t *count_label;

static void show_count(void)
{
    lv_label_set_text_fmt(count_label, "Taps: %d", (int)taps);
}

static void load_taps(void)
{
    if (solis_store_get_i32(STORE_NS, STORE_KEY, &taps)) {
        SOLIS_LOGI(TAG, "loaded %d taps", (int)taps);
    } else {
        taps = 0;
        SOLIS_LOGI(TAG, "nothing saved yet, starting at 0");
    }
}

static void save_taps(void)
{
    if (solis_store_set_i32(STORE_NS, STORE_KEY, taps)) {
        SOLIS_LOGI(TAG, "saved %d taps", (int)taps);
    } else {
        SOLIS_LOGE(TAG, "couldn't save %d taps", (int)taps);
    }
}

static void on_tap(lv_event_t *e)
{
    (void)e;
    taps++;
    SOLIS_LOGI(TAG, "tap: %d", (int)taps);
    show_count();
}

static void on_reset(lv_event_t *e)
{
    (void)e;
    taps = 0;
    SOLIS_LOGI(TAG, "reset");
    show_count();
}

/* A double click isn't used here, so it's left to the launcher (recents). */
static bool on_button(solis_button_t button, solis_press_t press)
{
    if (button != SOLIS_BUTTON_BOOT) {
        return false;
    }
    if (press == SOLIS_PRESS_CLICK) {
        taps++;
        SOLIS_LOGI(TAG, "BOOT click: %d", (int)taps);
    } else if (press == SOLIS_PRESS_LONG) {
        taps = 0;
        SOLIS_LOGI(TAG, "BOOT long press: reset");
    } else {
        return false;
    }
    show_count();
    return true;
}

static void create(lv_obj_t *screen)
{
    load_taps();

    count_label = lv_label_create(screen);
    lv_obj_align(count_label, LV_ALIGN_CENTER, 0, -110);
    show_count();

    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_size(button, 220, 90);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xF28C28), 0);
    lv_obj_center(button);
    lv_obj_add_event_cb(button, on_tap, LV_EVENT_CLICKED, NULL);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, "Tap me");
    lv_obj_center(label);

    lv_obj_t *reset_button = lv_button_create(screen);
    /* Below "Tap me", and above the bottom edge, which is for the home gesture. */
    lv_obj_set_size(reset_button, 160, 70);
    lv_obj_set_style_radius(reset_button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(reset_button, lv_color_hex(0x3A3A3C), 0);
    lv_obj_align(reset_button, LV_ALIGN_CENTER, 0, 115);
    lv_obj_add_event_cb(reset_button, on_reset, LV_EVENT_CLICKED, NULL);

    lv_obj_t *reset_label = lv_label_create(reset_button);
    lv_label_set_text(reset_label, "Reset");
    lv_obj_center(reset_label);
}

static void destroy(void)
{
    save_taps();
    count_label = NULL; /* deleted with the screen */
}

const solis_app_t counter_app = {
    .id = "counter",
    .name = "Counter",
    .icon = SOLIS_ICON_HAND_TAP,
    .color = 0x03c3cf,
    .create = create,
    .destroy = destroy,
    .pause =
        save_taps, /* going home or to recents: save, so other apps see the latest count */
    .button = on_button,
};
