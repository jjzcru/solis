/* Settings -> Display & Brightness, Appearance, and Action Button. */
#include "settings_page.h"
#include "settings_ui.h"
#include "solis_action.h"

static lv_obj_t *brightness_value;

static void on_brightness(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    int value = lv_slider_get_value(slider);
    /* Apply while dragging; save once, on release, to spare the flash. */
    bool released = lv_event_get_code(e) == LV_EVENT_RELEASED;
    solis_settings_set_brightness(value, released);
    lv_label_set_text_fmt(brightness_value, "%d%%", value);
}

static void on_raise_to_wake(lv_event_t *e)
{
    solis_settings_set_raise_to_wake(
        ui_switched_on(e));
}

static void on_tap_to_wake(lv_event_t *e)
{
    solis_settings_set_tap_to_wake(
        ui_switched_on(e));
}

static void build_display(lv_obj_t *column)
{
    ui_caption(column, "Brightness");
    lv_obj_t *c = ui_card(column);
    lv_obj_t *top =
        ui_row(c, SOLIS_ICON_SUN, 0xFF9F0A, "Screen brightness", "", false);
    brightness_value = lv_obj_get_child(top, -1);
    lv_label_set_text_fmt(brightness_value, "%d%%",
                          solis_settings_brightness());

    ui_slider_row(c, SOLIS_ICON_SUN_DIM, SOLIS_ICON_SUN, 5, 100,
               solis_settings_brightness(), on_brightness);

    ui_caption(column, "Screen");
    lv_obj_t *screen_card = ui_card(column);
    ui_switch_row(screen_card, SOLIS_ICON_HAND_WAVING, 0x30D158, "Raise to wake", solis_settings_raise_to_wake(), on_raise_to_wake);
    ui_switch_row(screen_card, SOLIS_ICON_HAND_TAP, 0xFF9F0A, "Tap to wake", solis_settings_tap_to_wake(), on_tap_to_wake);
    ui_note(column, "A press of the power button turns the screen off and on, "
                 "like a phone's side button. Raising "
                 "the watch to look at it, or a tap, also turns it on, if "
                 "they're switched on above.");
}

enum { LIGHT, DARK, AUTOMATIC };

static void on_appearance(lv_event_t *e)
{
    int picked = ui_picked(e);
    if (picked == AUTOMATIC) {
        solis_settings_set_light_auto();
    } else {
        solis_settings_set_light(picked == LIGHT);
    }
    settings_show(&settings_appearance_page);
}

static void set_light_from(int minute)
{
    solis_schedule_t times = solis_settings_light_times();
    times.from = minute;
    solis_settings_set_light_times(times);
}

static void set_dark_from(int minute)
{
    solis_schedule_t times = solis_settings_light_times();
    times.to = minute;
    solis_settings_set_light_times(times);
}

static void on_light_from(lv_event_t *e)
{
    (void)e;
    settings_pick_time("Light from", solis_settings_light_times().from,
                       &settings_appearance_page, set_light_from);
}

static void on_dark_from(lv_event_t *e)
{
    (void)e;
    settings_pick_time("Dark from", solis_settings_light_times().to,
                       &settings_appearance_page, set_dark_from);
}

static void time_row(lv_obj_t *c, const char *title, int minute,
                     lv_event_cb_t cb)
{
    char text[16];
    solis_settings_format_time(minute / 60, minute % 60, true, text,
                               sizeof text);
    ui_tap_row(ui_row(c, NULL, 0, title, text, true), cb, NULL);
}

static void build_appearance(lv_obj_t *column)
{
    lv_obj_t *c = ui_card(column);
    bool light = solis_settings_light(), by_time = solis_settings_light_auto();
    ui_option(c, SOLIS_ICON_SUN, 0xFF9F0A, "Light", light && !by_time,
              on_appearance, LIGHT);
    ui_option(c, SOLIS_ICON_MOON, 0x5E5CE6, "Dark", !light && !by_time,
              on_appearance, DARK);
    ui_option(c, SOLIS_ICON_CIRCLE_HALF, 0x636366, "Automatic", by_time,
              on_appearance, AUTOMATIC);
    if (by_time) {
        lv_obj_t *times = ui_card(column);
        solis_schedule_t s = solis_settings_light_times();
        time_row(times, "Light from", s.from, on_light_from);
        time_row(times, "Dark from", s.to, on_dark_from);
        int64_t now;
        if (!solis_platform_clock(&now)) {
            ui_note(column, "The clock isn't set, so it stays as it is. Set it "
                            "in General, Date & Time, or connect to Wi-Fi.");
        }
    }
    ui_note(column, "For Settings and the home screen. Dark uses less battery: "
                 "on this screen, black is off.");
}

static void describe_appearance(char *out, size_t size)
{
    int64_t now;
    solis_schedule_t s = solis_settings_light_times();
    snprintf(out, size, "%d|%d|%d|%d|%d", solis_settings_light_auto(), s.from,
             s.to, solis_platform_clock(&now), solis_settings_24_hour());
}

static void on_action(lv_event_t *e)
{
    solis_settings_set_action(
        solis_action_get((size_t)ui_picked(e)).id);
    settings_show(&settings_action_page);
}

static void build_action(lv_obj_t *column)
{
    ui_note(column, "What holding the BOOT button does. Counter uses it to reset, "
                 "while it's open.");
    lv_obj_t *c = ui_card(column);
    for (size_t i = 0; i < solis_action_count(); i++) {
        solis_action_t action = solis_action_get(i);
        ui_option(c, action.icon, 0x636366, action.name,
               strcmp(action.name, solis_action_chosen().name) == 0, on_action,
               (int)i);
    }
}

/* ---- the pages ---- */

static const char *brightness(char *out, size_t size)
{
    snprintf(out, size, "%d%%", solis_settings_brightness());
    return out;
}

const settings_page_t settings_display_page = {
    .name = "Display & Brightness",
    .title = "Display",
    .icon = SOLIS_ICON_SUN,
    .color = 0xFF9F0A,
    .parent = &settings_home_page,
    .build = build_display,
    .value = brightness,
};

static const char *appearance(char *out, size_t size)
{
    (void)out;
    (void)size;
    return solis_settings_light_auto() ? "Automatic"
           : solis_settings_light()    ? "Light"
                                       : "Dark";
}

const settings_page_t settings_appearance_page = {
    .name = "Appearance",
    .icon = SOLIS_ICON_CIRCLE_HALF,
    .color = 0x5E5CE6,
    .parent = &settings_home_page,
    .build = build_appearance,
    .value = appearance,
    .describe = describe_appearance,
};

const settings_page_t settings_action_page = {
    .name = "Action Button",
    .title = "Action",
    .icon = SOLIS_ICON_CURSOR_CLICK,
    .color = 0x0A84FF,
    .parent = &settings_home_page,
    .build = build_action,
};
