/* Settings -> Sound. */
#include "settings_page.h"
#include "settings_ui.h"

static lv_obj_t *volume_value;

static void on_volume(lv_event_t *e)
{
    int value = lv_slider_get_value(lv_event_get_target(e));
    bool released = lv_event_get_code(e) == LV_EVENT_RELEASED;
    solis_settings_set_volume(value, released);
    lv_label_set_text_fmt(volume_value, "%d%%", value);
    if (released) {
        solis_platform_play(SOLIS_SOUND_CHIME); /* hear the new level */
    }
}

static void on_mute(lv_event_t *e)
{
    solis_settings_set_muted(
        ui_switched_on(e));
    settings_show(&settings_sound_page);
}

static void on_charging(lv_event_t *e)
{
    solis_settings_set_charging_sound(ui_switched_on(e));
}

static void on_test_sound(lv_event_t *e)
{
    (void)e;
    solis_platform_play(SOLIS_SOUND_CHIME);
}

static void build(lv_obj_t *column)
{
    if (!solis_platform_sound_available()) {
        ui_unavailable(column, &settings_sound_page,
                       "This device has no speaker.");
        return;
    }
    bool muted = solis_settings_muted();

    ui_caption(column, "Volume");
    lv_obj_t *c = ui_card(column);
    lv_obj_t *top =
        ui_row(c, muted ? SOLIS_ICON_SPEAKER_SLASH : SOLIS_ICON_SPEAKER_HIGH,
            0xFF375F, "Volume", "", false);
    volume_value = lv_obj_get_child(top, -1);
    lv_label_set_text_fmt(volume_value, muted ? "Muted" : "%d%%",
                          solis_settings_volume());
    lv_obj_t *slider =
        ui_slider_row(c, SOLIS_ICON_SPEAKER_LOW, SOLIS_ICON_SPEAKER_HIGH, 0, 100,
                   solis_settings_volume(), on_volume);
    if (muted) { /* the level comes back when unmuted */
        lv_obj_add_state(slider, LV_STATE_DISABLED);
        lv_obj_set_style_opa(lv_obj_get_parent(slider), LV_OPA_40, 0);
    }

    lv_obj_t *options = ui_card(column);
    ui_switch_row(options, NULL, 0, "Mute", muted, on_mute);
    if (!muted) {
        ui_action_row(options, "Play test sound", ACCENT_COLOR, on_test_sound);
    }
    ui_switch_row(ui_card(column), SOLIS_ICON_LIGHTNING_FILL, 0x30D158,
                  "Charging sound", solis_settings_charging_sound(),
                  on_charging);
    ui_note(column, "A chime when the cable goes in.");
}

static const char *value(char *out, size_t size)
{
    if (!solis_platform_sound_available()) {
        return "Unavailable";
    }
    if (solis_settings_muted()) {
        return "Muted";
    }
    snprintf(out, size, "%d%%", solis_settings_volume());
    return out;
}

const settings_page_t settings_sound_page = {
    .name = "Sound",
    .icon = SOLIS_ICON_SPEAKER_HIGH,
    .color = 0xFF375F,
    .parent = &settings_home_page,
    .build = build,
    .value = value,
};
