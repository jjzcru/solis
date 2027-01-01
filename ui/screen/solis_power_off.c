#include "solis_power_off.h"

#include "lvgl.h"
#include "solis_battery.h"
#include "solis_icons.h"
#include "solis_log.h"
#include "solis_platform.h"
#include "solis_screen.h"

#define TAG "power"
#define SLIDER_WIDTH 300
#define SLIDER_HEIGHT 72
#define KNOB_INSET 6
#define ENOUGH 90 /* percent of the way across */

static lv_obj_t *overlay;
static lv_obj_t *message;
static lv_timer_t *wait_timer;

static void forget(void)
{
    if (wait_timer) {
        lv_timer_delete(wait_timer);
        wait_timer = NULL;
    }
    overlay = message = NULL;
}

void solis_power_off_close(void)
{
    lv_obj_t *old = overlay;
    forget();
    if (old) {
        lv_obj_delete(old);
    }
}

static void on_cancel(lv_event_t *e)
{
    (void)e;
    lv_obj_delete_async(overlay); /* async: we're in one of its events */
    forget();
}

/* Still running: the power didn't go. */
static void on_still_on(lv_timer_t *timer)
{
    (void)timer;
    lv_timer_delete(wait_timer);
    wait_timer = NULL;
    SOLIS_LOGE(TAG, "couldn't power off");
    lv_label_set_text(message, "Couldn't power off.\nUnplug the cable and try "
                               "again,\nor keep holding the power button.");
}

static void power_off(void)
{
    SOLIS_LOGI(TAG, "powering off");
    solis_battery_save();
    lv_label_set_text(message, "Powering off...");
    lv_refr_now(NULL);
    wait_timer = lv_timer_create(on_still_on, SOLIS_POWER_OFF_WAIT_MS, NULL);
    solis_platform_power_off();
}

static void on_slide(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    if (wait_timer) {
        return; /* already going */
    }
    if (lv_slider_get_value(slider) >= ENOUGH) {
        lv_slider_set_value(slider, 100, LV_ANIM_OFF);
        power_off();
    } else {
        lv_slider_set_value(slider, 0, LV_ANIM_ON); /* let go: slides back */
    }
}

void solis_power_off_show(void)
{
    solis_power_off_close();

    overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(overlay);
    lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *slider = lv_slider_create(overlay);
    lv_obj_remove_style_all(slider);
    lv_obj_set_size(slider, SLIDER_WIDTH, SLIDER_HEIGHT);
    lv_obj_align(slider, LV_ALIGN_TOP_MID, 0, 120);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0x2C2C2E), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
    /* The knob is as tall as the slider's inside; padding at the sides keeps
     * it within the ends. */
    lv_obj_set_style_pad_hor(slider, SLIDER_HEIGHT / 2, LV_PART_MAIN);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_bg_color(slider, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, -KNOB_INSET, LV_PART_KNOB);
    lv_obj_set_style_bg_image_src(slider, SOLIS_ICON_POWER, LV_PART_KNOB);
    lv_obj_set_style_text_font(slider, &solis_icons_32, LV_PART_KNOB);
    lv_obj_set_style_text_color(slider, lv_color_hex(0xFF453A), LV_PART_KNOB);
    /* Only dragging the knob moves it: a tap at the far end must not. */
    lv_obj_add_flag(slider, LV_OBJ_FLAG_ADV_HITTEST);
    lv_slider_set_range(slider, 0, 100);
    lv_obj_add_event_cb(slider, on_slide, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(slider, on_slide, LV_EVENT_PRESS_LOST, NULL);

    message = lv_label_create(overlay);
    lv_obj_set_style_text_font(message, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(message, lv_color_hex(0x8E8E93), 0);
    lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(message, "Slide to power off");
    lv_obj_align(message, LV_ALIGN_TOP_MID, 0, 212);

    lv_obj_t *cancel = lv_button_create(overlay);
    lv_obj_set_size(cancel, 72, 72);
    lv_obj_align(cancel, LV_ALIGN_TOP_MID, 0, 296);
    lv_obj_set_style_radius(cancel, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(cancel, lv_color_hex(0x2C2C2E), 0);
    lv_obj_set_style_shadow_width(cancel, 0, 0);
    lv_obj_add_event_cb(cancel, on_cancel, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cross = lv_label_create(cancel);
    lv_obj_set_style_text_font(cross, &solis_icons_32, 0);
    lv_obj_set_style_text_color(cross, lv_color_white(), 0);
    lv_label_set_text(cross, SOLIS_ICON_X);
    lv_obj_center(cross);

    solis_screen_set_on(true);
}

bool solis_power_off_visible(void)
{
    return overlay != NULL;
}
