/* The original tap counter, as an app. The count survives closing the app
 * (it's a static), but not a reboot. */
#include "solis_app.h"

static int taps;

static void on_tap(lv_event_t *e)
{
    lv_obj_t *label = lv_event_get_user_data(e);
    taps++;
    lv_label_set_text_fmt(label, "Taps: %d", taps);
}

static void on_reset(lv_event_t *e)
{
    taps = 0;
    lv_obj_t *label = lv_event_get_user_data(e);
    lv_label_set_text_fmt(label, "Taps: %d", taps);
}

static void create(lv_obj_t *screen)
{
    lv_obj_t *count = lv_label_create(screen);
    lv_label_set_text_fmt(count, "Taps: %d", taps);
    lv_obj_align(count, LV_ALIGN_CENTER, 0, -110);

    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_size(button, 220, 90);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xF28C28), 0);
    lv_obj_center(button);
    lv_obj_add_event_cb(button, on_tap, LV_EVENT_CLICKED, count);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, "Tap me!");
    lv_obj_center(label);

    lv_obj_t *reset_button = lv_button_create(screen);
    /* Below "Tap me", and above the bottom edge, which is for the home gesture. */
    lv_obj_set_size(reset_button, 160, 70);
    lv_obj_set_style_radius(reset_button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(reset_button, lv_color_hex(0x3A3A3C), 0);
    lv_obj_align(reset_button, LV_ALIGN_CENTER, 0, 115);
    lv_obj_add_event_cb(reset_button, on_reset, LV_EVENT_CLICKED, count);

    lv_obj_t *reset_label = lv_label_create(reset_button);
    lv_label_set_text(reset_label, "Clear");
    lv_obj_center(reset_label);
}

const solis_app_t counter_app = {
    .id = "counter",
    .name = "Counter",
    .icon = SOLIS_ICON_HAND_TAP,
    .color = 0x03c3cf,
    .create = create,
};
