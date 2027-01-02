#include "solis_action.h"

#include <stdio.h>
#include <string.h>

#include "solis_app.h"
#include "solis_launcher.h"
#include "solis_log.h"
#include "solis_settings.h"

#define TAG "action"
#define BANNER_MS 1500
#define BANNER_Y 74 /* under the status bar */

static const solis_action_t switches[] = {
    {"none", "Nothing", SOLIS_ICON_X},
    {"mute", "Mute", SOLIS_ICON_SPEAKER_SLASH},
    {"dnd", "Do Not Disturb", SOLIS_ICON_MOON},
    {"low_power", "Low Power Mode", SOLIS_ICON_BATTERY_LOW},
    {"airplane", "Airplane Mode", SOLIS_ICON_AIRPLANE},
};
#define SWITCH_COUNT (sizeof switches / sizeof switches[0])

size_t solis_action_count(void)
{
    return SWITCH_COUNT + solis_app_count;
}

solis_action_t solis_action_get(size_t index)
{
    if (index < SWITCH_COUNT) {
        return switches[index];
    }
    static char id[32]; /* good until the next call */
    const solis_app_t *app = solis_apps[index - SWITCH_COUNT];
    snprintf(id, sizeof id, "app:%s", app->id);
    return (solis_action_t){id, app->name, app->icon};
}

/* Its index; 0, nothing, if it isn't there. */
static size_t chosen(void)
{
    for (size_t i = 0; i < solis_action_count(); i++) {
        if (strcmp(solis_action_get(i).id, solis_settings_action()) == 0) {
            return i;
        }
    }
    return 0;
}

solis_action_t solis_action_chosen(void)
{
    return solis_action_get(chosen());
}

/* ---- the banner ---- */

static lv_obj_t *banner;
static lv_timer_t *timer;

void solis_action_stop(void)
{
    if (timer) {
        lv_timer_delete(timer);
        timer = NULL;
    }
    if (banner) {
        lv_obj_delete(banner);
        banner = NULL;
    }
}

static void on_timer(lv_timer_t *t)
{
    (void)t;
    solis_action_stop();
}

static void show_banner(const solis_action_t *action, bool on)
{
    solis_action_stop();
    banner = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(banner);
    lv_obj_remove_flag(banner, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(banner, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(banner, LV_SIZE_CONTENT, 48);
    lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, BANNER_Y);
    lv_obj_set_style_radius(banner, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(banner, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(banner, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(banner, lv_color_hex(0x3A3A3C), 0);
    lv_obj_set_style_border_width(banner, 1, 0);
    lv_obj_set_style_text_color(banner, lv_color_white(), 0);
    lv_obj_set_style_pad_hor(banner, 20, 0);
    lv_obj_set_style_pad_column(banner, 10, 0);
    lv_obj_set_flex_flow(banner, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(banner, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *icon = lv_label_create(banner);
    lv_obj_set_style_text_font(icon, &solis_icons_24, 0);
    lv_label_set_text(icon, action->icon);
    lv_obj_t *text = lv_label_create(banner);
    lv_obj_set_style_text_font(text, &lv_font_montserrat_16, 0);
    lv_label_set_text_fmt(text, "%s %s", action->name, on ? "on" : "off");
    timer = lv_timer_create(on_timer, BANNER_MS, NULL);
}

void solis_action_run(void)
{
    size_t index = chosen();
    solis_action_t action = solis_action_get(index);
    if (index == 0) {
        return;
    }
    SOLIS_LOGI(TAG, "%s", action.id);
    if (index >= SWITCH_COUNT) {
        solis_launcher_open(solis_apps[index - SWITCH_COUNT]);
        return;
    }
    bool on = false;
    if (strcmp(action.id, "mute") == 0) {
        on = !solis_settings_muted();
        solis_settings_set_muted(on);
    } else if (strcmp(action.id, "dnd") == 0) {
        on = !solis_settings_dnd_now();
        solis_settings_set_dnd(on);
    } else if (strcmp(action.id, "low_power") == 0) {
        on = !solis_settings_low_power();
        solis_settings_set_low_power(on);
    } else if (strcmp(action.id, "airplane") == 0) {
        on = !solis_settings_airplane();
        solis_settings_set_airplane(on);
    }
    show_banner(&action, on);
}
