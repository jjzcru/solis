/* The original tap counter, as an app. The count survives closing the app
 * (it's a static), but not a reboot. The BOOT button counts too: click to add
 * one, hold to reset. */
#include "solis_app.h"

static int taps;
static lv_obj_t *count_label;

static void show_count(void)
{
    lv_label_set_text_fmt(count_label, "Taps: %d", taps);
}

static void on_tap(lv_event_t *e)
{
    (void)e;
    taps++;
    show_count();
}

static void on_reset(lv_event_t *e)
{
    (void)e;
    taps = 0;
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
    } else if (press == SOLIS_PRESS_LONG) {
        taps = 0;
    } else {
        return false;
    }
    show_count();
    return true;
}

static void create(lv_obj_t *screen)
{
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
    count_label = NULL; /* deleted with the screen */
}

const solis_app_t counter_app = {
    .id = "counter",
    .name = "Counter",
    .icon = SOLIS_ICON_HAND_TAP,
    .color = 0x03c3cf,
    .create = create,
    .destroy = destroy,
    .button = on_button,
};
