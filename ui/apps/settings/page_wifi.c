/* Settings -> Wi-Fi: the network in use and its signal, the ones nearby, and the
 * saved ones. page_wifi_setup.c has the pages for joining one. */
#include "settings_page.h"
#include "settings_ui.h"

#define MAX_NETWORKS 12

/* The signal of the network in use, kept up to date without a redraw. */
static struct {
    lv_obj_t *icon, *value, *bar; /* bar NULL: not shown */
    int rssi; /* averaged: it wobbles */
} meter;

static char saved_shown[SOLIS_WIFI_SSID_MAX + 1]; /* on its page */

/* The filled icons: each is the whole fan with the signal shaded in, so all
 * three are the same size and line up (the outline ones shrink to the bottom). */
static const char *signal_icon(int rssi)
{
    return rssi > -60   ? SOLIS_ICON_WIFI_HIGH_FILL
           : rssi > -70 ? SOLIS_ICON_WIFI_MEDIUM_FILL
                        : SOLIS_ICON_WIFI_LOW_FILL;
}

/* One line for the Wi-Fi row on the list. */
const char *settings_wifi_summary(char *buf, size_t size)
{
    if (!solis_platform_wifi_available()) {
        return "Unavailable";
    }
    if (!solis_settings_wifi_enabled()) {
        return "Off";
    }
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    switch (solis_platform_wifi_state(ssid, sizeof ssid)) {
    case SOLIS_WIFI_CONNECTED:
        snprintf(buf, size, "%s", ssid);
        return buf;
    case SOLIS_WIFI_CONNECTING:
        return "Joining...";
    default:
        return "Not connected";
    }
}

static void on_wifi_switch(lv_event_t *e)
{
    bool on = ui_switched_on(e);
    solis_settings_set_wifi_enabled(on);
    if (on) {
        solis_platform_wifi_scan();
    }
    settings_show(&settings_wifi_page);
}

static void on_network(lv_event_t *e)
{
    lv_obj_t *r = lv_event_get_current_target(e);
    bool secure = (bool)(intptr_t)lv_event_get_user_data(e);
    /* The title label holds the network's name. */
    const char *ssid = lv_label_get_text(lv_obj_get_child(r, 0));
    if (secure && !solis_settings_wifi_is_saved(ssid)) {
        settings_wifi_ask_password(ssid);
        return;
    }
    solis_settings_wifi_join(ssid, secure ? NULL : "");
    settings_show(&settings_wifi_page);
}

static void on_saved_network(lv_event_t *e)
{
    snprintf(saved_shown, sizeof saved_shown, "%s",
             solis_settings_wifi_saved(
                 (int)(intptr_t)lv_event_get_user_data(e)));
    settings_show(&settings_wifi_network_page);
}

static void on_join_saved(lv_event_t *e)
{
    (void)e;
    solis_settings_wifi_join(saved_shown, NULL);
    settings_show(&settings_wifi_page);
}

static void on_forget_saved(lv_event_t *e)
{
    (void)e;
    solis_settings_wifi_forget(saved_shown);
    settings_show(&settings_wifi_saved_page);
}

static void on_auto_join(lv_event_t *e)
{
    solis_settings_wifi_set_auto_join(saved_shown, ui_switched_on(e));
}

static void on_disconnect(lv_event_t *e)
{
    (void)e;
    solis_settings_wifi_disconnect();
    settings_show(&settings_wifi_page);
}

static void on_forget(lv_event_t *e)
{
    (void)e;
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    solis_platform_wifi_state(ssid, sizeof ssid);
    solis_settings_wifi_forget(ssid);
    settings_show(&settings_wifi_page);
}

static void on_search(lv_event_t *e)
{
    (void)e;
    solis_platform_wifi_scan();
    settings_show(&settings_wifi_page);
}

/* ---- the signal of the network in use ---- */

static void paint_signal(bool animated)
{
    int rssi = meter.rssi;
    const char *word = rssi > -60   ? "Strong"
                       : rssi > -70 ? "Good"
                       : rssi > -80 ? "Weak"
                                    : "Very weak";
    lv_label_set_text(meter.icon, signal_icon(rssi));
    lv_label_set_text_fmt(meter.value, "%s, %d dBm", word, rssi);
    /* -90 dBm hardly works; more than -50 makes no difference. */
    lv_bar_set_value(meter.bar, LV_CLAMP(4, (rssi + 90) * 100 / 40, 100),
                     animated ? LV_ANIM_ON : LV_ANIM_OFF);
    lv_obj_set_style_bg_color(meter.bar,
                              lv_color_hex(rssi > -70   ? GOOD_COLOR
                                           : rssi > -80 ? LOW_POWER_COLOR
                                                        : DANGER_COLOR),
                              LV_PART_INDICATOR);
}

static void update_signal(void)
{
    solis_network_info_t info;
    solis_platform_network(&info);
    if (!meter.bar || !info.rssi) {
        return;
    }
    /* A quarter of the way, and at least 1, so it gets there. */
    int off = info.rssi - meter.rssi;
    int step = off / 4 ? off / 4 : (off > 0) - (off < 0);
    if (step) {
        meter.rssi += step;
        paint_signal(true);
    }
}

static void signal_rows(lv_obj_t *c)
{
    solis_network_info_t info;
    solis_platform_network(&info);
    if (!info.rssi) {
        return;
    }
    lv_obj_t *r = ui_row(c, NULL, 0, "Signal", "", false);
    meter.value = lv_obj_get_child(r, -1);
    lv_obj_set_style_max_width(meter.value, 190, 0);
    meter.icon = ui_text(r, "", &solis_icons_24, TEXT_COLOR);

    meter.bar = ui_bar(c, 0, GOOD_COLOR);
    meter.rssi = info.rssi;
    paint_signal(false);
}

/* ---- the saved networks ---- */

static bool in_range(const char *ssid)
{
    static solis_wifi_network_t found[MAX_NETWORKS];
    int count = solis_platform_wifi_networks(found, MAX_NETWORKS);
    for (int i = 0; i < count; i++) {
        if (strcmp(found[i].ssid, ssid) == 0) {
            return true;
        }
    }
    return false;
}

static bool connected_to(const char *ssid)
{
    char now[SOLIS_WIFI_SSID_MAX + 1];
    return solis_platform_wifi_state(now, sizeof now) ==
               SOLIS_WIFI_CONNECTED &&
           strcmp(now, ssid) == 0;
}

static void build_saved(lv_obj_t *column)
{
    lv_obj_t *c = ui_card(column);
    int count = solis_settings_wifi_saved_count();
    for (int i = 0; i < count; i++) {
        const char *ssid = solis_settings_wifi_saved(i);
        ui_tap_row(ui_row(c, NULL, 0, ssid,
                    connected_to(ssid) ? "Connected"
                    : in_range(ssid)   ? "In range"
                                       : NULL,
                    true),
                on_saved_network, (void *)(intptr_t)i);
    }
    if (!count) {
        ui_row(c, NULL, 0, "No saved networks", NULL, false);
    }
    ui_note(column, "When a network is out of range, the watch joins the "
                 "strongest of these by itself, unless its Auto-join "
                 "is off.");
}

static void build_network(lv_obj_t *column)
{
    meter.bar = NULL;
    lv_obj_t *c = ui_card(column);
    if (connected_to(saved_shown)) {
        ui_row(c, NULL, 0, "Status", "Connected", false);
        signal_rows(c);
    } else {
        ui_row(c, NULL, 0, "Status",
            in_range(saved_shown) ? "In range" : "Not in range", false);
        ui_action_row(c, "Join", ACCENT_COLOR, on_join_saved);
    }
    ui_switch_row(ui_card(column), NULL, 0, "Auto-join",
                  solis_settings_wifi_auto_join(saved_shown), on_auto_join);
    ui_note(column, "Off, the watch doesn't join this network by itself: only "
                    "when you choose it.");
    ui_action_row(ui_card(column), "Forget this network", DANGER_COLOR,
               on_forget_saved);
}

static void build_wifi(lv_obj_t *column)
{
    meter.bar = NULL;
    bool available = solis_platform_wifi_available();
    bool on = solis_settings_wifi_enabled();
    lv_obj_t *toggle =
        ui_switch_row(ui_card(column), SOLIS_ICON_WIFI_HIGH, ACCENT_COLOR,
                      "Wi-Fi", on, on_wifi_switch);
    if (!available) {
        lv_obj_add_state(toggle, LV_STATE_DISABLED);
    }

    if (!available) {
        ui_note(column, "This device has no Wi-Fi.");
        return;
    }
    static const settings_page_t *const phone[] = {&settings_wifi_phone_page};
    settings_rows(ui_card(column), phone, SETTINGS_COUNT(phone));
    if (!on) {
        ui_note(column, "Turn Wi-Fi on to join a network and set the clock from "
                     "the internet.");
        return;
    }

    char ssid[SOLIS_WIFI_SSID_MAX + 1] = "";
    solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
    bool looking = solis_settings_wifi_looking();

    if (state == SOLIS_WIFI_CONNECTED || state == SOLIS_WIFI_CONNECTING ||
        (state == SOLIS_WIFI_FAILED && !looking)) {
        ui_caption(column, "Current network");
        lv_obj_t *now = ui_card(column);
        const char *how = state == SOLIS_WIFI_CONNECTED    ? "Connected"
                          : state == SOLIS_WIFI_CONNECTING ? "Joining..."
                                                           : "Couldn't join";
        lv_obj_t *n = ui_row(now, NULL, 0, ssid, how, false);
        if (state == SOLIS_WIFI_FAILED) {
            lv_obj_set_style_text_color(lv_obj_get_child(n, -1),
                                        lv_color_hex(DANGER_COLOR), 0);
        } else {
            if (state == SOLIS_WIFI_CONNECTED) {
                signal_rows(now);
            }
            ui_action_row(now, "Disconnect", ACCENT_COLOR, on_disconnect);
        }
        if (solis_settings_wifi_is_saved(ssid)) {
            ui_action_row(now, "Forget this network", DANGER_COLOR, on_forget);
        }
    } else if (looking) {
        ui_caption(column, "Current network");
        ui_row(ui_card(column), NULL, 0, "Looking for saved networks", NULL, false);
    }
    if (solis_settings_wifi_saved_count()) {
        static const settings_page_t *const saved[] = {
            &settings_wifi_saved_page};
        settings_rows(ui_card(column), saved, SETTINGS_COUNT(saved));
    }

    /* Networks nearby, strongest first. */
    bool scanning = solis_platform_wifi_scanning();
    ui_caption(column, scanning ? "Searching for networks..." : "Nearby networks");
    static solis_wifi_network_t found[MAX_NETWORKS];
    int count = solis_platform_wifi_networks(found, MAX_NETWORKS);
    lv_obj_t *nearby = ui_card(column);
    for (int i = 0; i < count; i++) {
        bool connected_here =
            state == SOLIS_WIFI_CONNECTED && strcmp(found[i].ssid, ssid) == 0;
        lv_obj_t *n = ui_row(nearby, NULL, 0, found[i].ssid, NULL, false);
        if (connected_here) {
            ui_text(n, SOLIS_ICON_CHECK, &solis_icons_24, ACCENT_COLOR);
        } else {
            ui_tap_row(n, on_network, (void *)(intptr_t)found[i].secure);
        }
        if (found[i].secure) {
            /* 21 px: the same height as the 24 px Wi-Fi icon (see ui/CMakeLists.txt). */
            ui_text(n, SOLIS_ICON_LOCK_SIMPLE_FILL, &solis_icons_21, TEXT_COLOR);
        }
        ui_text(n, signal_icon(found[i].rssi), &solis_icons_24, TEXT_COLOR);
    }
    if (count == 0) {
        ui_row(nearby, NULL, 0, scanning ? "Searching..." : "No networks found",
            NULL, false);
    }
    if (!scanning) {
        ui_tap_row(ui_row(ui_card(column), SOLIS_ICON_ARROW_CLOCKWISE, 0x636366,
                    "Search again", NULL, false),
                on_search, NULL);
    }
}

/* ---- the pages ---- */

static void describe_saved(char *out, size_t size)
{
    size_t n = 0;
    out[0] = '\0';
    for (int i = 0; i < solis_settings_wifi_saved_count() && n < size;
         i++) {
        const char *name = solis_settings_wifi_saved(i);
        n += (size_t)snprintf(out + n, size - n, "|%s%d%d", name,
                              connected_to(name), in_range(name));
    }
}

static void describe_wifi(char *out, size_t size)
{
    char ssid[SOLIS_WIFI_SSID_MAX + 1] = "";
    solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
    size_t n = (size_t)snprintf(
        out, size, "%d|%d|%d|%d|%d|%s", solis_settings_wifi_enabled(),
        (int)state, solis_platform_wifi_scanning(),
        solis_settings_wifi_looking(), solis_settings_wifi_saved_count(),
        ssid);
    solis_wifi_network_t found[MAX_NETWORKS];
    int count = solis_platform_wifi_networks(found, MAX_NETWORKS);
    for (int i = 0; i < count && n < size; i++) {
        /* Signal bars, not raw dBm: those wobble on every scan. */
        n += (size_t)snprintf(out + n, size - n, "|%s%d", found[i].ssid,
                              found[i].rssi > -60   ? 3
                              : found[i].rssi > -70 ? 2
                                                    : 1);
    }
}

/* Fresh results each time the page opens. */
static void search_again(void)
{
    if (solis_settings_wifi_enabled()) {
        solis_platform_wifi_scan();
    }
}

const settings_page_t settings_wifi_page = {
    .name = "Wi-Fi",
    .icon = SOLIS_ICON_WIFI_HIGH,
    .color = 0x0A84FF,
    .parent = &settings_home_page,
    .build = build_wifi,
    .value = settings_wifi_summary,
    .describe = describe_wifi,
    .update = update_signal,
    .opened = search_again,
};

static const char *saved_count(char *out, size_t size)
{
    snprintf(out, size, "%d", solis_settings_wifi_saved_count());
    return out;
}

const settings_page_t settings_wifi_saved_page = {
    .name = "Saved networks",
    .title = "Saved",
    .parent = &settings_wifi_page,
    .build = build_saved,
    .value = saved_count,
    .describe = describe_saved,
};

const settings_page_t settings_wifi_network_page = {
    .name = saved_shown,
    .parent = &settings_wifi_saved_page,
    .build = build_network,
    .describe = describe_saved,
    .update = update_signal,
};
