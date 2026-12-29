#include "solis_ui.h"
#include "solis_platform.h"

static int taps;

static void on_tap(lv_event_t *e)
{
    lv_obj_t *label = lv_event_get_user_data(e);
    taps++;
    lv_label_set_text_fmt(label, "Taps: %d", taps);
}

void solis_ui_init(void)
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_text_color(screen, lv_color_white(), 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "solis");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -110);

    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_size(button, 220, 90);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xF28C28), 0);
    lv_obj_center(button);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, "Tap me");
    lv_obj_set_style_text_font(label, &lv_font_montserrat_28, 0);
    lv_obj_center(label);
    lv_obj_add_event_cb(button, on_tap, LV_EVENT_CLICKED, label);

    lv_obj_t *platform = lv_label_create(screen);
    lv_label_set_text_fmt(platform, "running on %s", solis_platform_name());
    lv_obj_set_style_text_color(platform, lv_color_hex(0x9A9A9A), 0);
    lv_obj_align(platform, LV_ALIGN_CENTER, 0, 110);
}
