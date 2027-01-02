/* The Settings menu: groups of pages, as on an iPhone. */
#include "settings_page.h"
#include "settings_ui.h"

static const settings_page_t *const connections[] = {
    &settings_wifi_page,
    &settings_bluetooth_page,
    &settings_battery_page,
};
static const settings_page_t *const device[] = {
    &settings_general_page,
    &settings_appearance_page,
    &settings_action_page,
    &settings_display_page,
};
static const settings_page_t *const sound[] = {
    &settings_sound_page,
    &settings_dnd_page,
};

static void on_airplane(lv_event_t *e)
{
    solis_settings_set_airplane(ui_switched_on(e)); /* describe redraws */
}

static void build(lv_obj_t *column)
{
    lv_obj_t *c = ui_card(column);
    ui_switch_row(c, SOLIS_ICON_AIRPLANE, 0xFF9F0A, "Airplane Mode",
                  solis_settings_airplane(), on_airplane);
    settings_rows(c, connections, SETTINGS_COUNT(connections));
    settings_rows(ui_card(column), device, SETTINGS_COUNT(device));
    settings_rows(ui_card(column), sound, SETTINGS_COUNT(sound));
}

static void describe(char *out, size_t size)
{
    snprintf(out, size, "%d", solis_settings_airplane());
    settings_describe_rows(connections, SETTINGS_COUNT(connections), out, size);
    settings_describe_rows(device, SETTINGS_COUNT(device), out, size);
    settings_describe_rows(sound, SETTINGS_COUNT(sound), out, size);
}

const settings_page_t settings_home_page = {
    .name = "Settings",
    .build = build,
    .describe = describe,
};
