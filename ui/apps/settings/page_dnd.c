/* Settings -> Do Not Disturb, after the iPhone's. */
#include "settings_page.h"
#include "settings_ui.h"

static void on_switch(lv_event_t *e)
{
    solis_settings_set_dnd(ui_switched_on(e)); /* describe redraws */
}

static void on_schedule(lv_event_t *e)
{
    solis_settings_set_dnd_scheduled(ui_switched_on(e));
}

static void set_from(int minute)
{
    solis_schedule_t s = solis_settings_dnd_schedule();
    s.from = minute;
    solis_settings_set_dnd_schedule(s);
}

static void set_to(int minute)
{
    solis_schedule_t s = solis_settings_dnd_schedule();
    s.to = minute;
    solis_settings_set_dnd_schedule(s);
}

static void on_from(lv_event_t *e)
{
    (void)e;
    settings_pick_time("From", solis_settings_dnd_schedule().from,
                       &settings_dnd_page, set_from);
}

static void on_to(lv_event_t *e)
{
    (void)e;
    settings_pick_time("To", solis_settings_dnd_schedule().to,
                       &settings_dnd_page, set_to);
}

static const char *time_text(int minute, char *out, size_t size)
{
    return solis_settings_format_time(minute / 60, minute % 60, true, out,
                                      size);
}

static void build(lv_obj_t *column)
{
    ui_switch_row(ui_card(column), SOLIS_ICON_MOON_FILL, 0x5E5CE6,
                  "Do Not Disturb", solis_settings_dnd_now(), on_switch);
    ui_note(column, "No sounds by themselves, and the screen doesn't light up "
                    "by itself. A low battery still shows once you look.");

    ui_caption(column, "Schedule");
    lv_obj_t *c = ui_card(column);
    bool scheduled = solis_settings_dnd_scheduled();
    ui_switch_row(c, NULL, 0, "Every day", scheduled, on_schedule);
    if (!scheduled) {
        return;
    }
    solis_schedule_t s = solis_settings_dnd_schedule();
    char text[16];
    ui_tap_row(ui_row(c, NULL, 0, "From", time_text(s.from, text, sizeof text),
                      true),
               on_from, NULL);
    ui_tap_row(ui_row(c, NULL, 0, "To", time_text(s.to, text, sizeof text),
                      true),
               on_to, NULL);
    int64_t now;
    if (!solis_platform_clock(&now)) {
        ui_note(column, "The clock isn't set, so this does nothing yet. Set it "
                        "in General, Date & Time, or connect to Wi-Fi.");
    } else {
        ui_note(column, "If you turn it off during these hours, it comes on "
                        "again the next day.");
    }
}

static void describe(char *out, size_t size)
{
    int64_t now;
    solis_schedule_t s = solis_settings_dnd_schedule();
    snprintf(out, size, "%d|%d|%d|%d|%d|%d", solis_settings_dnd_now(),
             solis_settings_dnd_scheduled(), s.from, s.to,
             solis_platform_clock(&now), solis_settings_24_hour());
}

static const char *value(char *out, size_t size)
{
    (void)out;
    (void)size;
    return solis_settings_dnd_now() ? "On" : "";
}

const settings_page_t settings_dnd_page = {
    .name = "Do Not Disturb",
    .title = "Focus",
    .icon = SOLIS_ICON_MOON_FILL,
    .color = 0x5E5CE6,
    .parent = &settings_home_page,
    .build = build,
    .value = value,
    .describe = describe,
};
