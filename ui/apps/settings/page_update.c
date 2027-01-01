/* Settings -> General -> Software Update, after the iPhone's page. */
#include "settings_page.h"
#include "settings_ui.h"
#include "solis_updates.h"

static lv_obj_t *bar, *percent; /* while installing */

static void on_check(lv_event_t *e)
{
    (void)e;
    solis_updates_check();
}

static void on_install(lv_event_t *e)
{
    (void)e;
    solis_updates_install();
}

static void on_auto(lv_event_t *e)
{
    solis_updates_set_auto(ui_switched_on(e));
}

static void build_available(lv_obj_t *column, const solis_update_t *u)
{
    ui_caption(column, u->from_mac ? "From your Mac" : "New version");
    lv_obj_t *c = ui_card(column);
    char size[16];
    unsigned tenths = (unsigned)((u->info.size / 1024 * 10 + 512) / 1024);
    snprintf(size, sizeof size, "%u.%u MB", tenths / 10, tenths % 10);
    ui_wide_value(ui_row(c, NULL, 0, "Solis", u->info.version, false));
    if (u->state == SOLIS_UPDATE_INSTALLING ||
        u->state == SOLIS_UPDATE_INSTALLED) {
        lv_obj_t *r = ui_row(c, NULL, 0,
                             u->state == SOLIS_UPDATE_INSTALLED
                                 ? "Restarting..."
                                 : "Installing...",
                             "0%", false);
        percent = lv_obj_get_child(r, -1);
        bar = ui_bar(c, 0, ACCENT_COLOR);
        lv_label_set_text_fmt(percent, "%d%%", u->percent);
        lv_bar_set_value(bar, u->percent, LV_ANIM_OFF);
        ui_note(column, "You can keep using the watch. It restarts by itself "
                        "when it's done.");
        return;
    }
    ui_row(c, NULL, 0, "Size", size, false);
    bool battery = solis_updates_enough_battery();
    if (battery && solis_updates_online()) {
        ui_action_row(c, "Install now", ACCENT_COLOR, on_install);
    }
    if (u->state == SOLIS_UPDATE_INSTALL_FAILED) {
        ui_note(column, "It couldn't be installed. Nothing has changed; you can "
                        "try again.");
    }
    if (!battery) {
        ui_note(column, "To install it, charge the watch to 20% or plug it in.");
    }
    if (u->info.notes[0]) {
        ui_note(column, u->info.notes);
    }
}

static void build(lv_obj_t *column)
{
    bar = percent = NULL;
    solis_update_t u;
    solis_platform_update(&u);
    bool online = solis_updates_online();

    lv_obj_t *c = ui_card(column);
    ui_row(c, NULL, 0, "Installed", solis_updates_version(), false);
    bool idle = false;
    switch (u.state) {
    case SOLIS_UPDATE_CHECKING:
        ui_row(c, NULL, 0, "Checking...", NULL, false);
        break;
    case SOLIS_UPDATE_AVAILABLE:
    case SOLIS_UPDATE_INSTALL_FAILED:
        idle = true;
        build_available(column, &u);
        break;
    case SOLIS_UPDATE_INSTALLING:
    case SOLIS_UPDATE_INSTALLED:
        build_available(column, &u);
        break;
    case SOLIS_UPDATE_CURRENT:
        idle = true;
        ui_note(column, "Solis is up to date.");
        break;
    case SOLIS_UPDATE_CHECK_FAILED:
        idle = true;
        ui_note(column, "Couldn't check for updates. Try again later.");
        break;
    case SOLIS_UPDATE_NONE:
        idle = true;
        break;
    }
    if (idle && online) {
        ui_action_row(ui_card(column), "Check for updates", ACCENT_COLOR,
                      on_check);
    } else if (idle) {
        ui_note(column, "Connect to Wi-Fi to look for updates.");
    }
    ui_switch_row(ui_card(column), NULL, 0, "Check every day",
                  solis_updates_auto(), on_auto);
    ui_note(column, "Updates come from Solis's page on GitHub, which sees the "
                    "watch's internet address. Nothing is installed until you "
                    "tap Install now.");
}

static void describe(char *out, size_t size)
{
    solis_update_t u;
    solis_platform_update(&u);
    snprintf(out, size, "%d|%s|%s|%d|%d", u.state, u.info.version, u.info.build,
             solis_updates_online(), solis_updates_enough_battery());
}

static void update(void)
{
    solis_update_t u;
    solis_platform_update(&u);
    if (bar && u.state == SOLIS_UPDATE_INSTALLING) {
        lv_bar_set_value(bar, u.percent, LV_ANIM_OFF);
        lv_label_set_text_fmt(percent, "%d%%", u.percent);
    }
}

static const char *value(char *out, size_t size)
{
    if (!solis_updates_available()) {
        return "";
    }
    solis_update_t u;
    solis_platform_update(&u);
    snprintf(out, size, "%.11s", u.info.version);
    return out;
}

const settings_page_t settings_update_page = {
    .name = "Software Update",
    .title = "Update",
    .icon = SOLIS_ICON_DOWNLOAD_SIMPLE,
    .color = 0x8E8E93,
    .parent = &settings_general_page,
    .build = build,
    .value = value,
    .describe = describe,
    .update = update,
};
