/* Settings -> General -> Transfer or Reset: starting again, a little or
 * completely. Each opens a page that says what will be lost and asks. */
#include "settings_page.h"
#include "settings_ui.h"
#include "solis_battery.h"

/* A double tap on the row that opens a page must not also confirm it. */
#define DELIBERATE_MS 600
static uint32_t asked_at;

static const char *outcome; /* of the last one; NULL: nothing to say */

static void asked(void)
{
    asked_at = lv_tick_get();
}

static bool deliberate(void)
{
    return lv_tick_elaps(asked_at) >= DELIBERATE_MS;
}

/* What it does, and the button that does it. Going back is the way out. */
static void ask(lv_obj_t *column, const char *what, const char *action,
                uint32_t color, lv_event_cb_t cb)
{
    ui_note(column, what);
    ui_action_row(ui_card(column), action, color, cb);
}

static void finish(const char *what)
{
    outcome = what;
    settings_show(&settings_reset_page);
}

/* ---- restart ---- */

static void on_restart(lv_event_t *e)
{
    (void)e;
    if (deliberate()) {
        solis_battery_save();
        solis_platform_restart();
    }
}

static void build_restart(lv_obj_t *column)
{
    ask(column,
        "The watch starts again, with its apps closed. Nothing saved is lost.",
        "Restart now", ACCENT_COLOR, on_restart);
}

static const settings_page_t restart_page = {
    .name = "Restart",
    .icon = SOLIS_ICON_ARROW_CLOCKWISE,
    .color = 0x8E8E93,
    .parent = &settings_reset_page,
    .build = build_restart,
    .opened = asked,
    .starts_over = true,
};

/* ---- reset settings ---- */

static void on_reset(lv_event_t *e)
{
    (void)e;
    if (deliberate()) {
        finish(solis_settings_reset() ? "The settings were reset."
                                      : "Not every setting could be reset.");
    }
}

static void build_settings(lv_obj_t *column)
{
    ask(column,
        "Every setting goes back to how it came: brightness, sound, time zone, "
        "appearance and the rest. Wi-Fi networks and what apps have saved are "
        "kept.",
        "Reset settings", DANGER_COLOR, on_reset);
}

static const settings_page_t reset_settings_page = {
    .name = "Reset Settings",
    .title = "Settings",
    .icon = SOLIS_ICON_GEAR,
    .color = 0x8E8E93,
    .parent = &settings_reset_page,
    .build = build_settings,
    .opened = asked,
    .starts_over = true,
};

/* ---- forget the networks ---- */

static void on_forget(lv_event_t *e)
{
    (void)e;
    if (deliberate()) {
        finish(solis_settings_wifi_forget_all()
                   ? "The networks were forgotten."
                   : "The networks couldn't be forgotten.");
    }
}

static void build_networks(lv_obj_t *column)
{
    char what[160];
    int count = solis_settings_wifi_saved_count();
    if (!count) {
        ui_note(column, "No networks are saved.");
        return;
    }
    snprintf(what, sizeof what,
             "Erases %s and disconnects from Wi-Fi. To join again you'll need "
             "the password.",
             count == 1 ? "the saved network" : "every saved network");
    ask(column, what, "Forget networks", DANGER_COLOR, on_forget);
}

static const settings_page_t forget_networks_page = {
    .name = "Forget All Networks",
    .title = "Networks",
    .icon = SOLIS_ICON_WIFI_SLASH,
    .color = 0x0A84FF,
    .parent = &settings_reset_page,
    .build = build_networks,
    .opened = asked,
    .starts_over = true,
};

/* ---- erase everything ---- */

static void on_erase(lv_event_t *e)
{
    (void)e;
    if (deliberate() && !solis_settings_erase_everything()) {
        finish("It couldn't all be erased. Try again.");
    }
}

static void build_everything(lv_obj_t *column)
{
    ask(column,
        "Erases the settings, Wi-Fi networks and passwords, what apps have "
        "saved, the battery history, and the trusted Mac's key for updates. "
        "Then the watch restarts. This can't be undone.",
        "Erase everything", DANGER_COLOR, on_erase);
}

static const settings_page_t erase_page = {
    .name = "Erase Everything",
    .title = "Erase",
    .icon = SOLIS_ICON_TRASH,
    .color = 0xFF453A,
    .parent = &settings_reset_page,
    .build = build_everything,
    .opened = asked,
    .starts_over = true,
};

/* ---- the menu ---- */

static void build(lv_obj_t *column)
{
    static const settings_page_t *const restart[] = {&restart_page};
    static const settings_page_t *const resets[] = {
        &reset_settings_page,
        &forget_networks_page,
        &erase_page,
    };
    if (outcome) {
        ui_note(column, outcome);
    }
    settings_rows(ui_card(column), restart, SETTINGS_COUNT(restart));
    settings_rows(ui_card(column), resets, SETTINGS_COUNT(resets));
}

static void forget_outcome(void)
{
    outcome = NULL;
}

const settings_page_t settings_reset_page = {
    .name = "Transfer or Reset",
    .title = "Reset",
    .icon = SOLIS_ICON_ARROW_COUNTER_CLOCKWISE,
    .color = 0x8E8E93,
    .parent = &settings_general_page,
    .build = build,
    .left = forget_outcome,
};
