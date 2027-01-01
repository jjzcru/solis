#include "solis_battery_alert.h"

#include "lvgl.h"
#include "solis_log.h"
#include "solis_screen.h"
#include "solis_settings.h"
#include "solis_icons.h"

#define TAG "battery"

static lv_obj_t *alert;
static lv_timer_t *lit_timer; /* while it's the alert that lit the screen */

static void stop_lit_timer(void)
{
    if (lit_timer) {
        lv_timer_delete(lit_timer);
        lit_timer = NULL;
    }
}

static void on_lit_long_enough(lv_timer_t *timer)
{
    (void)timer;
    bool untouched =
        lv_display_get_inactive_time(NULL) >= SOLIS_BATTERY_ALERT_LIT_MS;
    stop_lit_timer();
    if (untouched) {
        solis_screen_set_on(false); /* the alert is there on waking */
    }
}

void solis_battery_alert_close(void)
{
    stop_lit_timer();
    if (alert) {
        lv_obj_delete(alert);
        alert = NULL;
    }
}

static void on_close(lv_event_t *e)
{
    (void)e;
    stop_lit_timer();
    lv_obj_delete_async(alert); /* async: we're in one of its events */
    alert = NULL;
}

static void on_low_power(lv_event_t *e)
{
    solis_settings_set_low_power(true);
    on_close(e);
}

static void add_text(const char *string, const lv_font_t *font, uint32_t color,
                     int32_t y)
{
    lv_obj_t *label = lv_label_create(alert);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, string);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
}

static void add_button(const char *title, uint32_t color, uint32_t text_color,
                       int32_t y, lv_event_cb_t cb)
{
    lv_obj_t *button = lv_button_create(alert);
    lv_obj_set_size(button, 250, 56);
    lv_obj_align(button, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(text_color), 0);
    lv_label_set_text(label, title);
    lv_obj_center(label);
}

void solis_battery_alert_show(int percent)
{
    solis_battery_alert_close();
    bool was_on = solis_screen_is_on();

    /* On the top layer, over apps and the edge gestures; clickable, so touches
     * don't reach what's under it. */
    alert = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(alert);
    lv_obj_set_size(alert, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(alert, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(alert, LV_OPA_COVER, 0);
    lv_obj_add_flag(alert, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(alert, LV_OBJ_FLAG_SCROLLABLE);

    bool offer = !solis_settings_low_power();
    int32_t y = offer ? 74 : 104;
    add_text(SOLIS_ICON_BATTERY_LOW, &solis_icons_48, 0xFF453A, y);
    add_text("Low Battery", &lv_font_montserrat_28, 0xFFFFFF, y + 60);
    char left[40];
    lv_snprintf(left, sizeof left, "%d%% of battery remaining", percent);
    add_text(left, &lv_font_montserrat_16, 0x8E8E93, y + 104);
    if (offer) {
        add_button("Low Power Mode", 0xFFD60A, 0x000000, y + 152, on_low_power);
    }
    add_button("Close", 0x2C2C2E, 0xFFFFFF, y + (offer ? 220 : 152), on_close);
    SOLIS_LOGI(TAG, "low: %d%%", percent);

    if (!was_on) {
        solis_screen_set_on(true);
        lit_timer =
            lv_timer_create(on_lit_long_enough, SOLIS_BATTERY_ALERT_LIT_MS, NULL);
    }
}

bool solis_battery_alert_visible(void)
{
    return alert != NULL;
}
