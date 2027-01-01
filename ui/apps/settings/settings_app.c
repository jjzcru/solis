/* Settings, after ESP-Brookesia's Settings app (brookesia_app_settings): a list
 * of sections in rounded cards, each opening a page with a header and back
 * button. Adapted to the round screen: a narrower centred column, a header low
 * enough to sit inside the circle, and room at the bottom for the home gesture.
 *
 * Pages: My device, Wi-Fi (and joining a network), Sound, Display &
 * brightness, Battery, General (Date & Time, and the time zones). A page whose hardware is missing shows as
 * unavailable, as Brookesia does without the service. The values themselves
 * live in solis_settings.h. */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "solis_app.h"
#include "solis_battery.h"
#include "solis_cities.h"
#include "solis_log.h"
#include "solis_platform.h"
#include "solis_settings.h"
#include "solis_ui.h"

#define TAG "settings"

/* Brookesia's dark palette, as the launcher uses. */
#define BG_COLOR 0x1A1A1A
#define CARD_COLOR 0x2C2C2E
#define DIVIDER_COLOR 0x3A3A3C
#define TEXT_COLOR 0xFFFFFF
#define SUBTLE_COLOR 0x8E8E93
#define ACCENT_COLOR 0x0A84FF
#define DANGER_COLOR 0xFF453A
#define GOOD_COLOR 0x30D158
#define CHARGE_COLOR 0x64D2FF
#define LOW_POWER_COLOR 0xFFD60A

#define COLUMN_WIDTH 330
#define HEADER_Y 30
#define HEADER_HEIGHT 52
#define LIST_TOP (HEADER_Y + HEADER_HEIGHT + 8)
#define ROW_HEIGHT 58
#define ICON_SIZE 34
#define CARD_RADIUS 16

#define MAX_NETWORKS 12
#define REFRESH_MS 400

typedef enum {
    PAGE_HOME,
    PAGE_DEVICE,
    PAGE_WIFI,
    PAGE_WIFI_JOIN,
    PAGE_WIFI_PHONE, /* set up from a phone: the setup hotspot */
    PAGE_SOUND,
    PAGE_DISPLAY,
    PAGE_BATTERY,
    PAGE_GENERAL,
    PAGE_DATE_TIME, /* under General */
    PAGE_SET_TIME,  /* under Date & Time, like the next */
    PAGE_TIME_ZONE,
    PAGE_CITIES, /* of one region, under Time zone */
    PAGE_SCREEN_TIMEOUT, /* Auto-lock, under Battery */
} page_t;

static lv_obj_t *screen;
static lv_obj_t *page;
static lv_obj_t
    *column_now; /* the current page's scrolling list, if it has one */
static page_t current;
static lv_obj_t *brightness_value;
static lv_obj_t *volume_value;
static lv_timer_t *refresh_timer;
static char
    shown[512]; /* what the current page was drawn from; see describe() */

/* The join page. */
static struct {
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    lv_obj_t *password;
    lv_obj_t *status;
    bool joining;
} join;

static void show(page_t which);
static const char *battery_text(char *out, size_t size);

static page_t parent_of(page_t which)
{
    if (which == PAGE_WIFI_JOIN || which == PAGE_WIFI_PHONE) {
        return PAGE_WIFI;
    }
    switch (which) {
    case PAGE_SCREEN_TIMEOUT:
        return PAGE_BATTERY;
    case PAGE_DATE_TIME:
        return PAGE_GENERAL;
    case PAGE_SET_TIME:
    case PAGE_TIME_ZONE:
        return PAGE_DATE_TIME;
    case PAGE_CITIES:
        return PAGE_TIME_ZONE;
    default:
        return PAGE_HOME;
    }
}

/* ---- building blocks ---- */

static lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static lv_obj_t *text(lv_obj_t *parent, const char *string,
                      const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, string);
    return label;
}

static void on_back(lv_event_t *e)
{
    (void)e;
    show(parent_of(current));
}

/* The header: a back button on sub-pages, and the title. */
static void header(const char *title, bool back)
{
    lv_obj_t *bar = box(page);
    lv_obj_set_size(bar, COLUMN_WIDTH, HEADER_HEIGHT);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, HEADER_Y);

    lv_obj_t *label = text(bar, title, &lv_font_montserrat_28, TEXT_COLOR);
    /* Long titles (a network's name) stop short of the back button. */
    lv_obj_set_style_max_width(label, COLUMN_WIDTH - 140, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_center(label);

    if (back) {
        lv_obj_t *button = lv_button_create(bar);
        lv_obj_set_size(button, 44, 44);
        lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(CARD_COLOR), 0);
        lv_obj_set_style_shadow_width(button, 0, 0);
        /* Inset so it stays inside the circle: at this height the screen's
         * visible edge is about 80 px in from the side. */
        lv_obj_align(button, LV_ALIGN_LEFT_MID, 22, 0);
        lv_obj_add_event_cb(button, on_back, LV_EVENT_CLICKED, NULL);
        lv_obj_t *arrow =
            text(button, SOLIS_ICON_CARET_LEFT, &solis_icons_24, TEXT_COLOR);
        lv_obj_center(arrow);
    }
}

/* The scrolling column under the header. */
static lv_obj_t *list(void)
{
    lv_obj_t *column = box(page);
    lv_obj_set_size(column, COLUMN_WIDTH + 20, SOLIS_SCREEN_SIZE - LIST_TOP);
    lv_obj_align(column, LV_ALIGN_TOP_MID, 0, LIST_TOP);
    lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(column, 10, 0);
    /* Room to scroll the last card above the curved bottom and the home gesture. */
    lv_obj_set_style_pad_bottom(column, 110, 0);
    lv_obj_add_flag(column, LV_OBJ_FLAG_SCROLLABLE);
    /* LVGL starts a drag on the clickable object under the finger and scrolls
     * the nearest scrollable parent. Cards, captions and info rows aren't
     * clickable, so the column must be: otherwise a drag that starts on them
     * lands on the screen, which doesn't scroll, and nothing moves. */
    lv_obj_add_flag(column, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(column, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(column, LV_SCROLLBAR_MODE_OFF);
    column_now = column;
    return column;
}

static lv_obj_t *caption(lv_obj_t *column, const char *string)
{
    lv_obj_t *label =
        text(column, string, &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_set_width(label, COLUMN_WIDTH - 24);
    return label;
}

static void note(lv_obj_t *column, const char *string)
{
    lv_obj_t *label = caption(column, string);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
}

/* A rounded card that holds rows. */
static lv_obj_t *card(lv_obj_t *column)
{
    lv_obj_t *c = box(column);
    lv_obj_set_size(c, COLUMN_WIDTH, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(c, CARD_RADIUS, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(CARD_COLOR), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_clip_corner(c, true, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    return c;
}

/* A row: optional coloured icon, title, value on the right, optional chevron.
 * Rows after the first in a card get a divider line above them. */
static lv_obj_t *row(lv_obj_t *c, const char *icon, uint32_t icon_color,
                     const char *title, const char *value, bool chevron)
{
    lv_obj_t *r = box(c);
    lv_obj_set_size(r, LV_PCT(100), ROW_HEIGHT);
    lv_obj_set_style_pad_hor(r, 12, 0);
    lv_obj_set_style_pad_column(r, 12, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(r, lv_color_hex(DIVIDER_COLOR), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_STATE_PRESSED);
    if (lv_obj_get_child_count(c) > 1) {
        lv_obj_set_style_border_side(r, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_width(r, 1, 0);
        lv_obj_set_style_border_color(r, lv_color_hex(DIVIDER_COLOR), 0);
    }

    if (icon) {
        lv_obj_t *badge = box(r);
        lv_obj_set_size(badge, ICON_SIZE, ICON_SIZE);
        lv_obj_set_style_radius(badge, 10, 0);
        lv_obj_set_style_bg_color(badge, lv_color_hex(icon_color), 0);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        lv_obj_t *glyph = text(badge, icon, &solis_icons_24, TEXT_COLOR);
        lv_obj_center(glyph);
    }

    lv_obj_t *t = text(r, title, &lv_font_montserrat_16, TEXT_COLOR);
    lv_obj_set_flex_grow(t, 1);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);

    if (value) {
        lv_obj_t *v = text(r, value, &lv_font_montserrat_16, SUBTLE_COLOR);
        lv_obj_set_style_max_width(v, 130, 0);
        lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
    }
    if (chevron) {
        text(r, SOLIS_ICON_CARET_RIGHT, &solis_icons_16, SUBTLE_COLOR);
    }
    return r;
}

/* Lets a row's value take more room, for a short title and a long value. */
static void wide_value(lv_obj_t *r)
{
    lv_obj_set_style_max_width(lv_obj_get_child(r, -1), 190, 0);
}

/* A row for a value too long to sit beside its title (an IPv6 address): the
 * value goes under it, on as many lines as it needs. */
static void tall_row(lv_obj_t *c, const char *title, const char *value)
{
    lv_obj_t *r = row(c, NULL, 0, title, NULL, false);
    lv_obj_set_height(r, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_ver(r, 14, 0);
    lv_obj_set_style_pad_row(r, 6, 0);
    lv_obj_set_flex_grow(lv_obj_get_child(r, 0), 0);
    lv_obj_t *v = text(r, value, &lv_font_montserrat_16, SUBTLE_COLOR);
    lv_obj_set_width(v, LV_PCT(100));
    lv_label_set_long_mode(v, LV_LABEL_LONG_WRAP);
}

/* A slider across a card, between a small and a large icon. Its callback gets
 * VALUE_CHANGED while dragging and RELEASED at the end. */
static lv_obj_t *slider_row(lv_obj_t *c, const char *low, const char *high,
                            int min, int max, int value, lv_event_cb_t cb)
{
    lv_obj_t *r = box(c);
    lv_obj_set_size(r, LV_PCT(100), ROW_HEIGHT);
    lv_obj_set_style_pad_hor(r, 16, 0);
    lv_obj_set_style_pad_column(r, 12, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    text(r, low, &solis_icons_16, SUBTLE_COLOR);
    lv_obj_t *slider = lv_slider_create(r);
    lv_obj_set_flex_grow(slider, 1);
    lv_obj_set_height(slider, 10);
    lv_slider_set_range(slider, min, max);
    lv_slider_set_value(slider, value, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, lv_color_hex(DIVIDER_COLOR),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(ACCENT_COLOR),
                              LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(TEXT_COLOR), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 6, LV_PART_KNOB);
    lv_obj_add_event_cb(slider, cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(slider, cb, LV_EVENT_RELEASED, NULL);
    text(r, high, &solis_icons_24, SUBTLE_COLOR);
    return slider;
}

/* A switch at the end of a row. */
static lv_obj_t *switch_in(lv_obj_t *r, bool on, lv_event_cb_t cb)
{
    lv_obj_t *toggle = lv_switch_create(r);
    lv_obj_set_style_bg_color(toggle, lv_color_hex(DIVIDER_COLOR),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_color(toggle, lv_color_hex(0x30D158),
                              LV_PART_INDICATOR | LV_STATE_CHECKED);
    if (on) {
        lv_obj_add_state(toggle, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(toggle, cb, LV_EVENT_VALUE_CHANGED, NULL);
    return toggle;
}

/* A row that does something when tapped. */
static lv_obj_t *tap_row(lv_obj_t *r, lv_event_cb_t cb, void *data)
{
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r, cb, LV_EVENT_CLICKED, data);
    return r;
}

/* A row whose title is an action, in a colour: "Forget this network". */
static void action_row(lv_obj_t *c, const char *title, uint32_t color,
                       lv_event_cb_t cb)
{
    lv_obj_t *r = tap_row(row(c, NULL, 0, title, NULL, false), cb, NULL);
    lv_obj_set_style_text_color(lv_obj_get_child(r, 0), lv_color_hex(color), 0);
}

static void on_open(lv_event_t *e)
{
    page_t target = (page_t)(intptr_t)lv_event_get_user_data(e);
    if (target == PAGE_WIFI && solis_settings_wifi_enabled()) {
        solis_platform_wifi_scan(); /* fresh results each time the page opens */
    }
    show(target);
}

/* A row that opens a page. */
static void nav_row(lv_obj_t *c, page_t target, const char *icon,
                    uint32_t color, const char *title, const char *value)
{
    tap_row(row(c, icon, color, title, value, true), on_open,
            (void *)(intptr_t)target);
}

/* ---- Wi-Fi, as the pages show it ---- */

/* The filled icons: each is the whole fan with the signal shaded in, so all
 * three are the same size and line up (the outline ones shrink to the bottom). */
static const char *signal_icon(int rssi)
{
    return rssi > -60   ? SOLIS_ICON_WIFI_HIGH_FILL
           : rssi > -70 ? SOLIS_ICON_WIFI_MEDIUM_FILL
                        : SOLIS_ICON_WIFI_LOW_FILL;
}

/* One line for the Wi-Fi row on the list. */
static const char *wifi_summary(char *buf, size_t size)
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

/* ---- pages ---- */

static void home_page(void)
{
    header("Settings", false);
    lv_obj_t *column = list();

    nav_row(card(column), PAGE_DEVICE, SOLIS_ICON_SPHERE, 0x5E5CE6, "My device",
            "Solis");

    char percent[8], wifi[SOLIS_WIFI_SSID_MAX + 1];
    lv_snprintf(percent, sizeof percent, "%d%%", solis_settings_brightness());
    lv_obj_t *main_card = card(column);
    nav_row(main_card, PAGE_WIFI, SOLIS_ICON_WIFI_HIGH, ACCENT_COLOR, "Wi-Fi",
            wifi_summary(wifi, sizeof wifi));
    char sound[16] = "Unavailable";
    if (solis_platform_sound_available()) {
        lv_snprintf(sound, sizeof sound,
                    solis_settings_muted() ? "Muted" : "%d%%",
                    solis_settings_volume());
    }
    nav_row(main_card, PAGE_SOUND, SOLIS_ICON_SPEAKER_HIGH, 0xFF375F, "Sound",
            sound);
    nav_row(main_card, PAGE_DISPLAY, SOLIS_ICON_SUN, 0xFF9F0A,
            "Display & brightness", percent);
    solis_status_t st;
    solis_platform_status(&st);
    char battery[16] = "None";
    if (st.battery_percent >= 0) {
        snprintf(battery, sizeof battery, "%d%%", st.battery_percent);
    }
    nav_row(main_card, PAGE_BATTERY, SOLIS_ICON_BATTERY_HIGH, GOOD_COLOR,
            "Battery", battery);
    nav_row(main_card, PAGE_GENERAL, SOLIS_ICON_GEAR, SUBTLE_COLOR, "General",
            NULL);
}

static void device_page(void)
{
    header("My device", true);
    lv_obj_t *column = list();

    /* A hero card: the device and the board it runs on. */
    lv_obj_t *hero = card(column);
    lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(hero, 14, 0);
    lv_obj_set_style_pad_row(hero, 4, 0);
    text(hero, SOLIS_ICON_SPHERE, &solis_icons_48, TEXT_COLOR);
    text(hero, "Solis", &lv_font_montserrat_28, TEXT_COLOR);
    lv_obj_t *board = text(hero, "Waveshare ESP32-S3\nTouch AMOLED 1.75\"",
                           &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_set_style_text_align(board, LV_TEXT_ALIGN_CENTER, 0);

    caption(column, "System");
    lv_obj_t *system = card(column);
    row(system, NULL, 0, "Version", SOLIS_VERSION, false);
    row(system, NULL, 0, "Platform", solis_platform_name(), false);
    row(system, NULL, 0, "Firmware", solis_platform_version(), false);
    char lvgl[16];
    lv_snprintf(lvgl, sizeof lvgl, "%d.%d.%d", LVGL_VERSION_MAJOR,
                LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
    row(system, NULL, 0, "LVGL", lvgl, false);
    char apps[8];
    lv_snprintf(apps, sizeof apps, "%d", (int)solis_app_count);
    row(system, NULL, 0, "Apps", apps, false);

    caption(column, "Network");
    lv_obj_t *network = card(column);
    char name[SOLIS_WIFI_SSID_MAX + 1];
    solis_network_info_t info;
    solis_platform_network(&info);
    wide_value(
        row(network, NULL, 0, "Name", wifi_summary(name, sizeof name), false));
    wide_value(row(network, NULL, 0, "MAC address",
                   info.mac[0] ? info.mac : "Unavailable", false));
    wide_value(row(network, NULL, 0, "IPv4", info.ipv4[0] ? info.ipv4 : "None",
                   false));
    if (info.ipv6[0]) {
        tall_row(network, "IPv6", info.ipv6);
    } else {
        row(network, NULL, 0, "IPv6", "None", false);
    }

    caption(column, "Status");
    lv_obj_t *status = card(column);
    uint32_t free_kb, total_kb;
    char memory[32] = "Unavailable";
    if (solis_platform_memory(&free_kb, &total_kb)) {
        lv_snprintf(memory, sizeof memory, "%lu of %lu KB",
                    (unsigned long)free_kb, (unsigned long)total_kb);
    }
    row(status, NULL, 0, "Free memory", memory, false);
    uint32_t s = lv_tick_get() / 1000;
    char uptime[24];
    lv_snprintf(uptime, sizeof uptime, "%02lu:%02lu:%02lu",
                (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60),
                (unsigned long)(s % 60));
    row(status, NULL, 0, "Uptime", uptime, false);
    char battery[24];
    row(status, NULL, 0, "Battery", battery_text(battery, sizeof battery),
        false);
}

/* Sound: shown, as Brookesia shows a page whose service is missing. */
static void unavailable_page(const char *title, const char *icon,
                             uint32_t color, const char *why)
{
    header(title, true);
    lv_obj_t *column = list();
    lv_obj_t *c = card(column);
    lv_obj_t *r = row(c, icon, color, title, "Unavailable", false);
    lv_obj_set_style_opa(r, LV_OPA_50, 0);
    note(column, why);
}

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
        lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
    show(PAGE_SOUND);
}

static void on_test_sound(lv_event_t *e)
{
    (void)e;
    solis_platform_play(SOLIS_SOUND_CHIME);
}

static void sound_page(void)
{
    if (!solis_platform_sound_available()) {
        unavailable_page("Sound", SOLIS_ICON_SPEAKER_HIGH, 0xFF375F,
                         "This device has no speaker.");
        return;
    }
    header("Sound", true);
    lv_obj_t *column = list();
    bool muted = solis_settings_muted();

    caption(column, "Volume");
    lv_obj_t *c = card(column);
    lv_obj_t *top =
        row(c, muted ? SOLIS_ICON_SPEAKER_SLASH : SOLIS_ICON_SPEAKER_HIGH,
            0xFF375F, "Volume", "", false);
    volume_value = lv_obj_get_child(top, -1);
    lv_label_set_text_fmt(volume_value, muted ? "Muted" : "%d%%",
                          solis_settings_volume());
    lv_obj_t *slider =
        slider_row(c, SOLIS_ICON_SPEAKER_LOW, SOLIS_ICON_SPEAKER_HIGH, 0, 100,
                   solis_settings_volume(), on_volume);
    if (muted) { /* the level comes back when unmuted */
        lv_obj_add_state(slider, LV_STATE_DISABLED);
        lv_obj_set_style_opa(lv_obj_get_parent(slider), LV_OPA_40, 0);
    }

    lv_obj_t *options = card(column);
    switch_in(row(options, NULL, 0, "Mute", NULL, false), muted, on_mute);
    if (!muted) {
        action_row(options, "Play test sound", ACCENT_COLOR, on_test_sound);
    }
}

static void on_wifi_switch(lv_event_t *e)
{
    bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
    solis_settings_set_wifi_enabled(on);
    if (on) {
        solis_platform_wifi_scan();
    }
    show(PAGE_WIFI);
}

static void on_network(lv_event_t *e)
{
    lv_obj_t *r = lv_event_get_current_target(e);
    bool secure = (bool)(intptr_t)lv_event_get_user_data(e);
    /* The title label holds the network's name. */
    const char *ssid = lv_label_get_text(lv_obj_get_child(r, 0));
    char saved[SOLIS_WIFI_SSID_MAX + 1];
    bool is_saved = solis_settings_wifi_saved(saved, sizeof saved) &&
                    strcmp(saved, ssid) == 0;
    if (secure && !is_saved) {
        snprintf(join.ssid, sizeof join.ssid, "%s", ssid);
        show(PAGE_WIFI_JOIN);
        return;
    }
    solis_settings_wifi_join(ssid, secure ? NULL : "");
    show(PAGE_WIFI);
}

static void on_rejoin(lv_event_t *e)
{
    (void)e;
    char saved[SOLIS_WIFI_SSID_MAX + 1];
    if (solis_settings_wifi_saved(saved, sizeof saved)) {
        solis_settings_wifi_join(saved, NULL);
    }
    show(PAGE_WIFI);
}

static void on_disconnect(lv_event_t *e)
{
    (void)e;
    solis_platform_wifi_disconnect();
    show(PAGE_WIFI);
}

static void on_forget(lv_event_t *e)
{
    (void)e;
    solis_settings_wifi_forget();
    show(PAGE_WIFI);
}

static void on_search(lv_event_t *e)
{
    (void)e;
    solis_platform_wifi_scan();
    show(PAGE_WIFI);
}

static void on_phone_setup(lv_event_t *e)
{
    (void)e;
    solis_settings_portal_start(); /* the page says so if it can't */
    show(PAGE_WIFI_PHONE);
}

static void on_portal_stop(lv_event_t *e)
{
    (void)e;
    show(PAGE_WIFI); /* leaving the page closes the hotspot */
}

/* What the phone setup is doing, in a few words. */
static void portal_progress(char *out, size_t size, uint32_t *color)
{
    const char *joining = solis_settings_portal_joining();
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
    *color = SUBTLE_COLOR;
    if (joining[0] && strcmp(ssid, joining) == 0 &&
        state == SOLIS_WIFI_CONNECTED) {
        snprintf(out, size, "Joined %s", joining);
        *color = 0x30D158;
    } else if (joining[0] && strcmp(ssid, joining) == 0 &&
               state == SOLIS_WIFI_FAILED) {
        snprintf(out, size, "Couldn't join %s", joining);
        *color = DANGER_COLOR;
    } else if (joining[0]) {
        snprintf(out, size, "Joining %s...", joining);
    } else if (solis_platform_portal_clients() > 0) {
        snprintf(out, size, "Phone connected");
        *color = TEXT_COLOR;
    } else {
        snprintf(out, size, "Waiting for your phone");
    }
}

static void phone_page(void)
{
    header("Phone setup", true);
    lv_obj_t *column = list();
    const solis_portal_t *portal = solis_settings_portal();
    if (!portal) {
        note(column, "Couldn't start the setup network. Try again, or turn "
                     "Wi-Fi off and on.");
        return;
    }

    /* A QR code phones' cameras read as "join this network". */
    char qr[96];
    int length = snprintf(qr, sizeof qr, "WIFI:T:WPA;S:%s;P:%s;;", portal->ssid,
                          portal->password);
    lv_obj_t *code = lv_qrcode_create(column);
    lv_qrcode_set_size(code, 150);
    lv_qrcode_set_dark_color(code, lv_color_black());
    lv_qrcode_set_light_color(code, lv_color_white());
    lv_obj_set_style_border_color(code, lv_color_white(), 0);
    lv_obj_set_style_border_width(code, 8,
                                  0); /* the quiet zone scanners need */
    lv_obj_set_style_radius(code, 8, 0);
    lv_qrcode_update(code, qr, (uint32_t)length);

    note(column, "Scan with your phone's camera to join the watch's network; "
                 "the setup page opens by itself. "
                 "Or join it by hand:");
    lv_obj_t *details = card(column);
    row(details, NULL, 0, "Network", portal->ssid, false);
    row(details, NULL, 0, "Password", portal->password, false);
    /* "http://" is noise on a small screen. */
    const char *url =
        strncmp(portal->url, "http://", 7) == 0 ? portal->url + 7 : portal->url;
    row(details, NULL, 0, "Then open", url, false);

    char progress[64];
    uint32_t color;
    portal_progress(progress, sizeof progress, &color);
    lv_obj_t *status = card(column);
    lv_obj_t *r = row(status, NULL, 0, progress, NULL, false);
    lv_obj_set_style_text_color(lv_obj_get_child(r, 0), lv_color_hex(color), 0);
    action_row(status, "Stop", DANGER_COLOR, on_portal_stop);
}

static void wifi_page(void)
{
    header("Wi-Fi", true);
    lv_obj_t *column = list();

    bool available = solis_platform_wifi_available();
    bool on = solis_settings_wifi_enabled();
    lv_obj_t *top = card(column);
    lv_obj_t *r =
        row(top, SOLIS_ICON_WIFI_HIGH, ACCENT_COLOR, "Wi-Fi", NULL, false);
    lv_obj_t *toggle = switch_in(r, on, on_wifi_switch);
    if (!available) {
        lv_obj_add_state(toggle, LV_STATE_DISABLED);
    }

    if (!available) {
        note(column, "This device has no Wi-Fi.");
        return;
    }
    tap_row(row(card(column), SOLIS_ICON_DEVICE_MOBILE, 0x5E5CE6,
                "Set up from phone", NULL, true),
            on_phone_setup, NULL);
    if (!on) {
        note(column, "Turn Wi-Fi on to join a network and set the clock from "
                     "the internet.");
        return;
    }

    char ssid[SOLIS_WIFI_SSID_MAX + 1] = "",
                                    saved[SOLIS_WIFI_SSID_MAX + 1] = "";
    solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
    bool has_saved = solis_settings_wifi_saved(saved, sizeof saved);
    bool active = state == SOLIS_WIFI_CONNECTED ||
                  state == SOLIS_WIFI_CONNECTING || state == SOLIS_WIFI_FAILED;

    /* The network in use, or the saved one. */
    if (active || has_saved) {
        caption(column, active ? "Current network" : "Saved network");
        lv_obj_t *now = card(column);
        if (active) {
            const char *how = state == SOLIS_WIFI_CONNECTED ? "Connected"
                              : state == SOLIS_WIFI_CONNECTING
                                  ? "Joining..."
                                  : "Couldn't join";
            lv_obj_t *n = row(now, NULL, 0, ssid, how, false);
            if (state == SOLIS_WIFI_FAILED) {
                lv_obj_set_style_text_color(lv_obj_get_child(n, -1),
                                            lv_color_hex(DANGER_COLOR), 0);
            }
        } else {
            tap_row(row(now, NULL, 0, saved, "Join", false), on_rejoin, NULL);
        }
        if (state == SOLIS_WIFI_CONNECTED || state == SOLIS_WIFI_CONNECTING) {
            action_row(now, "Disconnect", ACCENT_COLOR, on_disconnect);
        }
        if (has_saved) {
            action_row(now, "Forget this network", DANGER_COLOR, on_forget);
        }
    }

    /* Networks nearby, strongest first. */
    bool scanning = solis_platform_wifi_scanning();
    caption(column, scanning ? "Searching for networks..." : "Nearby networks");
    static solis_wifi_network_t found[MAX_NETWORKS];
    int count = solis_platform_wifi_networks(found, MAX_NETWORKS);
    lv_obj_t *nearby = card(column);
    for (int i = 0; i < count; i++) {
        bool connected_here =
            state == SOLIS_WIFI_CONNECTED && strcmp(found[i].ssid, ssid) == 0;
        lv_obj_t *n = row(nearby, NULL, 0, found[i].ssid, NULL, false);
        if (connected_here) {
            text(n, SOLIS_ICON_CHECK, &solis_icons_24, ACCENT_COLOR);
        } else {
            tap_row(n, on_network, (void *)(intptr_t)found[i].secure);
        }
        if (found[i].secure) {
            /* 21 px: the same height as the 24 px Wi-Fi icon (see ui/CMakeLists.txt). */
            text(n, SOLIS_ICON_LOCK_SIMPLE_FILL, &solis_icons_21, TEXT_COLOR);
        }
        text(n, signal_icon(found[i].rssi), &solis_icons_24, TEXT_COLOR);
    }
    if (count == 0) {
        row(nearby, NULL, 0, scanning ? "Searching..." : "No networks found",
            NULL, false);
    }
    if (!scanning) {
        tap_row(row(card(column), SOLIS_ICON_ARROW_CLOCKWISE, 0x636366,
                    "Search again", NULL, false),
                on_search, NULL);
    }
}

/* ---- joining a network: the password ---- */

static void on_join(lv_event_t *e)
{
    (void)e;
    const char *password = lv_textarea_get_text(join.password);
    size_t length = strlen(password);
    if (length < 8 || length > 63) {
        /* WPA2 and WPA3 passwords are 8 to 63 characters. */
        lv_label_set_text(join.status,
                          "Wi-Fi passwords have 8 to 63 characters.");
        lv_obj_set_style_text_color(join.status, lv_color_hex(DANGER_COLOR), 0);
        return;
    }
    solis_settings_wifi_join(join.ssid, password);
    join.joining = true;
    lv_label_set_text(join.status, "Joining...");
    lv_obj_set_style_text_color(join.status, lv_color_hex(SUBTLE_COLOR), 0);
}

static void on_cancel(lv_event_t *e)
{
    (void)e;
    show(PAGE_WIFI);
}

static void join_page(void)
{
    header(join.ssid, true);
    join.joining = false;

    lv_obj_t *field = lv_textarea_create(page);
    join.password = field;
    lv_obj_set_size(field, 290, 46);
    lv_obj_align(field, LV_ALIGN_TOP_MID, 0, LIST_TOP);
    lv_textarea_set_one_line(field, true);
    lv_textarea_set_password_mode(field, true);
    lv_textarea_set_max_length(field, 63);
    lv_textarea_set_placeholder_text(field, "Password");
    lv_obj_set_style_text_font(field, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(field, lv_color_hex(TEXT_COLOR), 0);
    lv_obj_set_style_text_color(field, lv_color_hex(SUBTLE_COLOR),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_bg_color(field, lv_color_hex(CARD_COLOR), 0);
    lv_obj_set_style_border_width(field, 0, 0);
    lv_obj_set_style_radius(field, 12, 0);
    lv_obj_set_style_pad_hor(field, 14, 0);
    lv_obj_add_state(field, LV_STATE_FOCUSED); /* show the cursor */

    /* The keyboard sits in the screen's widest band, around the middle: at its
     * top and bottom edges the circle is still about 400 px across. */
    lv_obj_t *keys = lv_keyboard_create(page);
    lv_obj_set_size(keys, 396, 200);
    lv_obj_align(keys, LV_ALIGN_TOP_MID, 0, LIST_TOP + 56);
    lv_keyboard_set_textarea(keys, field);
    lv_obj_set_style_bg_opa(keys, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(keys, 0, 0);
    lv_obj_set_style_pad_gap(keys, 4, 0);
    lv_obj_set_style_bg_color(keys, lv_color_hex(CARD_COLOR), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keys, lv_color_hex(DIVIDER_COLOR),
                              LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(keys, lv_color_hex(TEXT_COLOR), LV_PART_ITEMS);
    lv_obj_set_style_border_width(keys, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(keys, 0, LV_PART_ITEMS);
    lv_obj_set_style_radius(keys, 8, LV_PART_ITEMS);
    /* LVGL draws the control keys (1#, ABC, delete, ✓) as "checked". */
    lv_obj_set_style_bg_color(keys, lv_color_hex(0x48484A),
                              LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(keys, lv_color_hex(TEXT_COLOR),
                                LV_PART_ITEMS | LV_STATE_CHECKED);
    /* The ✓ key joins; the keyboard key goes back. */
    lv_obj_add_event_cb(keys, on_join, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(field, on_join, LV_EVENT_READY,
                        NULL); /* the ↵ key tells the field */
    lv_obj_add_event_cb(keys, on_cancel, LV_EVENT_CANCEL, NULL);

    join.status = text(page, "Type the password, then tap " LV_SYMBOL_OK,
                       &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_set_width(join.status, 270);
    lv_label_set_long_mode(join.status, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(join.status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(join.status, LV_ALIGN_TOP_MID, 0, LIST_TOP + 264);
}

/* While joining from the password page: back to Wi-Fi once joined, or say so. */
static void join_progress(void)
{
    if (!join.joining) {
        return;
    }
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
    if (strcmp(ssid, join.ssid) != 0 || state == SOLIS_WIFI_CONNECTING) {
        return;
    }
    join.joining = false;
    if (state == SOLIS_WIFI_CONNECTED) {
        show(PAGE_WIFI);
    } else {
        lv_label_set_text(join.status,
                          "Couldn't join. Check the password and try again.");
        lv_obj_set_style_text_color(join.status, lv_color_hex(DANGER_COLOR), 0);
    }
}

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
        lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void on_tap_to_wake(lv_event_t *e)
{
    solis_settings_set_tap_to_wake(
        lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void display_page(void)
{
    header("Display", true);
    lv_obj_t *column = list();

    caption(column, "Brightness");
    lv_obj_t *c = card(column);
    lv_obj_t *top =
        row(c, SOLIS_ICON_SUN, 0xFF9F0A, "Screen brightness", "", false);
    brightness_value = lv_obj_get_child(top, -1);
    lv_label_set_text_fmt(brightness_value, "%d%%",
                          solis_settings_brightness());

    slider_row(c, SOLIS_ICON_SUN_DIM, SOLIS_ICON_SUN, 5, 100,
               solis_settings_brightness(), on_brightness);

    caption(column, "Screen");
    lv_obj_t *screen_card = card(column);
    switch_in(row(screen_card, SOLIS_ICON_HAND_WAVING, 0x30D158,
                  "Raise to wake", NULL, false),
              solis_settings_raise_to_wake(), on_raise_to_wake);
    switch_in(row(screen_card, SOLIS_ICON_HAND_TAP, 0xFF9F0A, "Tap to wake",
                  NULL, false),
              solis_settings_tap_to_wake(), on_tap_to_wake);
    note(column, "A press of the power button turns the screen off and on, "
                 "like a phone's side button. Raising "
                 "the watch to look at it, or a tap, also turns it on, if "
                 "they're switched on above.");

    caption(column, "Appearance");
    lv_obj_t *appearance = card(column);
    row(appearance, SOLIS_ICON_MOON, 0x5E5CE6, "Theme", "Dark", false);
}

/* "30 seconds", "1 minute", "Never". */
static const char *timeout_name(int seconds, char *out, size_t size)
{
    if (seconds == 0) {
        snprintf(out, size, "Never");
    } else if (seconds % 60 == 0) {
        snprintf(out, size, "%d minute%s", seconds / 60,
                 seconds == 60 ? "" : "s");
    } else {
        snprintf(out, size, "%d seconds", seconds);
    }
    return out;
}

/* ---- battery, after the iPhone's page ---- */

/* "80%", or "80%, charging". */
static const char *battery_text(char *out, size_t size)
{
    solis_status_t st;
    solis_platform_status(&st);
    if (st.battery_percent < 0) {
        return "Unavailable";
    }
    snprintf(out, size, "%d%%%s", st.battery_percent,
             st.charging ? ", charging" : "");
    return out;
}

/* "Just now", "35 min ago", "2 h ago", "3 days ago"; "" if not known. */
static const char *ago(int32_t seconds, char *out, size_t size)
{
    int minutes = (int)(seconds / 60), hours = minutes / 60, days = hours / 24;
    if (seconds < 0) {
        return "";
    }
    if (minutes == 0) {
        return "Just now";
    }
    if (hours == 0) {
        snprintf(out, size, "%d min ago", minutes);
    } else if (days == 0) {
        snprintf(out, size, "%d h ago", hours);
    } else {
        snprintf(out, size, "%d day%s ago", days, days == 1 ? "" : "s");
    }
    return out;
}

/* The last charge in words: "Last charged to 92%", and "+57%, 35 min ago". */
static void last_charge(char *title, size_t title_size, char *detail,
                        size_t detail_size)
{
    solis_battery_charge_t charge;
    if (!solis_battery_last_charge(&charge)) {
        snprintf(title, title_size, "Last charge");
        snprintf(detail, detail_size, "None recorded yet");
        return;
    }
    char when[24];
    const char *age = ago(charge.age_s, when, sizeof when);
    snprintf(title, title_size, "Last charged to %d%%", charge.to);
    snprintf(detail, detail_size, "+%d%%%s%s", charge.to - charge.from,
             age[0] ? ", " : "", age);
}

/* "About 5 h left", or "" if it can't be told. */
static const char *time_left(char *out, size_t size)
{
    int minutes = (int)(solis_battery_left() / 60);
    if (minutes <= 0) {
        return "";
    }
    if (minutes < 60) {
        snprintf(out, size, "About %d min left", LV_MAX(minutes / 10 * 10, 10));
    } else if (minutes < 48 * 60) {
        snprintf(out, size, "About %d h left", (minutes + 30) / 60);
    } else {
        snprintf(out, size, "About %d days left", (minutes + 720) / 1440);
    }
    return out;
}

static uint32_t level_color(int percent)
{
    return percent <= 20 ? DANGER_COLOR : GOOD_COLOR;
}

/* The usage chart: a bar for each hour, as high as what was used in it, with the
 * number above; a strip under the hours on the charger. No bar and a strip is
 * an hour spent charging; a grey dash is an hour nothing is known about. */
#define CHART_WIDTH (COLUMN_WIDTH - 28)
#define CHART_STEP (CHART_WIDTH / SOLIS_BATTERY_HOURS)
#define CHART_BAR_WIDTH 24
#define CHART_BARS_HEIGHT 90
#define CHART_NUMBER_HEIGHT 20
#define CHART_MIN_TOP 10 /* percent: so 1% in an hour doesn't look like a lot */
#define LEVEL_BAR_WIDTH 6
#define LEVEL_STEP 8
#define LEVEL_WIDTH (SOLIS_BATTERY_LEVELS * LEVEL_STEP)
#define UNPICKED_OPA LV_OPA_40 /* the other bars, while one is picked */

static lv_obj_t *block(lv_obj_t *parent, int32_t x, int32_t y, int32_t w,
                       int32_t h, int32_t radius, uint32_t color)
{
    lv_obj_t *b = box(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, radius, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    return b;
}

/* A small label in the chart, centred on `x`. */
static void chart_text(lv_obj_t *c, const char *string, int32_t x, int32_t y,
                       uint32_t color)
{
    lv_obj_t *label = text(c, string, &lv_font_montserrat_14, color);
    lv_obj_set_width(label, 60);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(label, x - 30, y);
}

/* Under both charts: the hours, and what the strip means if there is one. Sets
 * the card's height to fit. */
static void chart_legend(lv_obj_t *c, int32_t left, int32_t width, int32_t base,
                         bool charged)
{
    const int32_t below = base + 14;
    chart_text(c, "8 h ago", left + 26, below, SUBTLE_COLOR);
    chart_text(c, "4 h ago", left + width / 2, below, SUBTLE_COLOR);
    chart_text(c, "Now", left + width - 15, below, SUBTLE_COLOR);
    if (charged) {
        block(c, left, below + 30, 16, 4, 0, CHARGE_COLOR);
        lv_obj_t *key =
            text(c, "On the charger", &lv_font_montserrat_14, SUBTLE_COLOR);
        lv_obj_set_pos(key, left + 24, below + 23);
    }
    lv_obj_set_height(c, below + (charged ? 52 : 30));
}

/* ---- picking a bar: tap it, or slide along the chart ---- */

typedef struct {
    int count;
    int32_t step;                 /* px from one bar to the next */
    void (*paint)(void);          /* shows the pick, or none */
    int picked;                   /* -1: none */
    int32_t from_x;               /* where the finger went down */
    bool sliding;
    lv_obj_t *chart, *label;      /* gone when `page` is redrawn */
} picker_t;

static void paint_levels(void);
static void paint_hours(void);
static picker_t level_picker = {.count = SOLIS_BATTERY_LEVELS,
                                .step = LEVEL_STEP,
                                .paint = paint_levels,
                                .picked = -1};
static picker_t hour_picker = {.count = SOLIS_BATTERY_HOURS,
                               .step = CHART_STEP,
                               .paint = paint_hours,
                               .picked = -1};

static void on_pick(lv_event_t *e)
{
    picker_t *p = lv_event_get_user_data(e);
    lv_point_t at;
    lv_indev_get_point(lv_event_get_indev(e), &at);
    lv_area_t a;
    lv_obj_get_coords(p->chart, &a);
    int bar = LV_CLAMP(0, (at.x - a.x1) / p->step, p->count - 1);
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        p->from_x = at.x;
        p->sliding = false;
        return;
    case LV_EVENT_PRESSING:
        /* Only once it moves sideways: it may be the start of a scroll. */
        if (!p->sliding && LV_ABS(at.x - p->from_x) < 10) {
            return;
        }
        p->sliding = true;
        break;
    case LV_EVENT_CLICKED:
        if (!p->sliding && bar == p->picked) {
            bar = -1; /* a second tap puts it back */
        }
        break;
    default:
        return;
    }
    if (bar != p->picked) {
        p->picked = bar;
        p->paint();
    }
}

static void pick_from(picker_t *p, lv_obj_t *chart, lv_obj_t *label)
{
    p->chart = chart;
    p->label = label;
    lv_obj_add_flag(chart, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(chart, on_pick, LV_EVENT_PRESSED, p);
    lv_obj_add_event_cb(chart, on_pick, LV_EVENT_PRESSING, p);
    lv_obj_add_event_cb(chart, on_pick, LV_EVENT_CLICKED, p);
    p->paint();
}

/* "14:15", or "3 h 10 min ago" while the clock isn't set. */
static void time_of(int32_t seconds_ago, char *out, size_t size)
{
    int64_t now;
    struct tm local;
    if (solis_platform_clock(&now)) {
        time_t then = (time_t)(now - seconds_ago);
        localtime_r(&then, &local);
        solis_settings_format_time(local.tm_hour, local.tm_min, true, out,
                                   size);
    } else {
        int minutes = (int)(seconds_ago / 60);
        snprintf(out, size, "%d:%02d ago", minutes / 60, minutes % 60);
    }
}

/* The label for bar `i` of `p`, each `bar_s` long: "14:15-14:30, 84%". The last
 * bar is still going on: it ends now. */
static void label_bar(const picker_t *p, int32_t bar_s, const char *value)
{
    int after = p->count - 1 - p->picked; /* bars after this one */
    int32_t last_end = solis_battery_slot_age() - SOLIS_BATTERY_SLOT_S;
    int32_t end = last_end + after * bar_s;
    char from[24], to[24] = "now";
    time_of(end + bar_s, from, sizeof from);
    if (after > 0) {
        time_of(end, to, sizeof to);
    }
    lv_label_set_text_fmt(p->label, "%s-%s, %s", from, to, value);
    lv_obj_set_style_text_color(p->label, lv_color_hex(TEXT_COLOR), 0);
}

/* The level chart: a bar for each quarter of an hour, red when low, over lines
 * at 0, 50 and 100%. Drawn by hand as one object, as it would take up to 64. */
static void fill(lv_layer_t *layer, int32_t x, int32_t y, int32_t w, int32_t h,
                 int32_t radius, uint32_t color, lv_opa_t opa)
{
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(color);
    dsc.bg_opa = opa;
    dsc.radius = radius;
    const lv_area_t area = {x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &dsc, &area);
}

static void draw_levels(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target(e), &a);
    for (int i = 0; i <= 2; i++) {
        fill(layer, a.x1, a.y1 + i * CHART_BARS_HEIGHT / 2, LEVEL_WIDTH, 1, 0,
             DIVIDER_COLOR, LV_OPA_COVER);
    }
    solis_battery_level_t levels[SOLIS_BATTERY_LEVELS];
    solis_battery_levels(levels);
    for (int i = 0; i < SOLIS_BATTERY_LEVELS; i++) {
        const int32_t x = a.x1 + i * LEVEL_STEP;
        if (levels[i].percent >= 0) {
            int32_t h = LV_MAX(levels[i].percent * CHART_BARS_HEIGHT / 100, 2);
            fill(layer, x + 1, a.y1 + CHART_BARS_HEIGHT - h, LEVEL_BAR_WIDTH, h,
                 h > 4 ? 2 : 0, level_color(levels[i].percent),
                 level_picker.picked < 0 || level_picker.picked == i
                     ? LV_OPA_COVER
                     : UNPICKED_OPA);
        }
        if (levels[i].on_charger) {
            fill(layer, x, a.y1 + CHART_BARS_HEIGHT + 4, LEVEL_STEP, 4, 0,
                 CHARGE_COLOR, LV_OPA_COVER);
        }
    }
}

static void paint_levels(void)
{
    lv_obj_invalidate(level_picker.chart);
    if (level_picker.picked < 0) {
        lv_label_set_text(level_picker.label, "");
        return;
    }
    solis_battery_level_t levels[SOLIS_BATTERY_LEVELS];
    solis_battery_levels(levels);
    char value[16] = "no data";
    if (levels[level_picker.picked].percent >= 0) {
        snprintf(value, sizeof value, "%d%%",
                 levels[level_picker.picked].percent);
    }
    label_bar(&level_picker, SOLIS_BATTERY_SLOT_S, value);
}

static void level_chart(lv_obj_t *column)
{
    solis_battery_level_t levels[SOLIS_BATTERY_LEVELS];
    solis_battery_levels(levels);
    bool charged = false;
    for (int i = 0; i < SOLIS_BATTERY_LEVELS; i++) {
        charged |= levels[i].on_charger;
    }

    lv_obj_t *c = card(column);
    lv_obj_set_layout(c, LV_LAYOUT_NONE); /* placed by hand, not in rows */
    lv_obj_t *title =
        text(c, "Battery level", &lv_font_montserrat_16, TEXT_COLOR);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 14, 12);

    lv_obj_t *picked = text(c, "", &lv_font_montserrat_14, TEXT_COLOR);
    lv_obj_align(picked, LV_ALIGN_TOP_RIGHT, -14, 14);

    const int32_t left = 14, top = 48;
    lv_obj_t *chart = box(c);
    lv_obj_set_pos(chart, left, top);
    lv_obj_set_size(chart, LEVEL_WIDTH, CHART_BARS_HEIGHT + 8);
    lv_obj_add_event_cb(chart, draw_levels, LV_EVENT_DRAW_MAIN, NULL);
    static const char *const lines[] = {"100%", "50%", "0%"};
    for (int i = 0; i <= 2; i++) {
        lv_obj_t *line =
            text(c, lines[i], &lv_font_montserrat_14, SUBTLE_COLOR);
        lv_obj_set_pos(line, left + LEVEL_WIDTH + 6,
                       top + i * CHART_BARS_HEIGHT / 2 - 8);
    }
    chart_legend(c, left, LEVEL_WIDTH, top + CHART_BARS_HEIGHT, charged);
    pick_from(&level_picker, chart, picked);
}

static lv_obj_t *hour_bars[SOLIS_BATTERY_HOURS]; /* NULL: no bar */

static void paint_hours(void)
{
    solis_battery_hour_t hours[SOLIS_BATTERY_HOURS];
    solis_battery_hours(hours);
    int total = 0, picked = hour_picker.picked;
    for (int i = 0; i < SOLIS_BATTERY_HOURS; i++) {
        total += hours[i].used;
        if (hour_bars[i]) {
            lv_obj_set_style_bg_opa(hour_bars[i],
                                    picked < 0 || picked == i ? LV_OPA_COVER
                                                              : UNPICKED_OPA,
                                    0);
        }
    }
    if (picked < 0) {
        lv_label_set_text_fmt(hour_picker.label, "%d%% used", total);
        lv_obj_set_style_text_color(hour_picker.label,
                                    lv_color_hex(SUBTLE_COLOR), 0);
        return;
    }
    char value[16];
    if (hours[picked].on_battery) {
        snprintf(value, sizeof value, "%d%%", hours[picked].used);
    } else {
        snprintf(value, sizeof value,
                 hours[picked].on_charger ? "charging" : "no data");
    }
    label_bar(&hour_picker, 3600, value);
}

static void usage_chart(lv_obj_t *column)
{
    solis_battery_hour_t hours[SOLIS_BATTERY_HOURS];
    solis_battery_hours(hours);
    int top = CHART_MIN_TOP;
    bool charged = false;
    for (int i = 0; i < SOLIS_BATTERY_HOURS; i++) {
        top = LV_MAX(top, hours[i].used);
        charged |= hours[i].on_charger;
    }

    lv_obj_t *c = card(column);
    lv_obj_set_layout(c, LV_LAYOUT_NONE); /* placed by hand, not in rows */
    lv_obj_t *title =
        text(c, "Usage per hour", &lv_font_montserrat_16, TEXT_COLOR);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 14, 12);
    lv_obj_t *sum = text(c, "", &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_align(sum, LV_ALIGN_TOP_RIGHT, -14, 14);

    const int32_t left = 14 + (CHART_WIDTH - CHART_STEP * 8) / 2;
    const int32_t base = 40 + CHART_NUMBER_HEIGHT + CHART_BARS_HEIGHT;
    for (int i = 0; i < SOLIS_BATTERY_HOURS; i++) {
        const int32_t x = left + i * CHART_STEP;
        const int32_t bar_x = x + (CHART_STEP - CHART_BAR_WIDTH) / 2;
        hour_bars[i] = NULL;
        if (hours[i].on_battery) {
            int32_t h = LV_MAX(hours[i].used * CHART_BARS_HEIGHT / top, 3);
            hour_bars[i] = block(c, bar_x, base - h, CHART_BAR_WIDTH, h,
                                 h > 8 ? 4 : 1, GOOD_COLOR);
            char used[16];
            snprintf(used, sizeof used, "%d%%", hours[i].used);
            chart_text(c, used, x + CHART_STEP / 2,
                       base - h - CHART_NUMBER_HEIGHT, TEXT_COLOR);
        } else if (!hours[i].on_charger) {
            block(c, bar_x + 6, base - 8, CHART_BAR_WIDTH - 12, 2, 0,
                  SUBTLE_COLOR);
        }
        if (hours[i].on_charger) {
            /* As wide as the hour, so neighbours join into one line. */
            block(c, x, base + 4, CHART_STEP, 4, 0, CHARGE_COLOR);
        }
    }
    block(c, left, base, CHART_STEP * SOLIS_BATTERY_HOURS, 1, 0, DIVIDER_COLOR);

    chart_legend(c, left, CHART_STEP * SOLIS_BATTERY_HOURS, base, charged);

    /* Over the bars, and clear: the whole hour's column can be tapped. */
    lv_obj_t *chart = box(c);
    lv_obj_set_pos(chart, left, 40);
    lv_obj_set_size(chart, CHART_STEP * SOLIS_BATTERY_HOURS, base - 40 + 8);
    pick_from(&hour_picker, chart, sum);
}

static void on_battery_percentage(lv_event_t *e)
{
    solis_settings_set_battery_percentage(
        lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void on_low_power(lv_event_t *e)
{
    /* refresh() then redraws the page: the colours and Auto-lock follow it. */
    solis_settings_set_low_power(
        lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void battery_page(void)
{
    header("Battery", true);
    lv_obj_t *column = list();
    solis_status_t st;
    solis_platform_status(&st);
    bool present = st.battery_percent >= 0;

    /* The charge now: the number, what it's doing, and a bar. */
    lv_obj_t *c = card(column);
    lv_obj_t *now = box(c);
    lv_obj_set_size(now, LV_PCT(100), 72);
    lv_obj_set_style_pad_hor(now, 14, 0);
    lv_obj_set_style_pad_column(now, 6, 0);
    lv_obj_set_flex_flow(now, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(now, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *number = text(now, "--", &lv_font_montserrat_48, TEXT_COLOR);
    if (present) {
        lv_label_set_text_fmt(number, "%d%%", st.battery_percent);
    }
    lv_obj_set_flex_grow(number, 1);
    if (st.charging) {
        text(now, SOLIS_ICON_LIGHTNING_FILL, &solis_icons_16, GOOD_COLOR);
    }
    text(now,
         !present                                  ? "No battery"
         : st.charging                             ? "Charging"
         : st.plugged && st.battery_percent == 100 ? "Fully charged"
         : st.plugged                              ? "Plugged in"
                                                   : "On battery",
         &lv_font_montserrat_16, SUBTLE_COLOR);

    lv_obj_t *track = box(c);
    lv_obj_set_size(track, COLUMN_WIDTH - 28, 10);
    lv_obj_set_style_margin_left(track, 14, 0);
    lv_obj_set_style_margin_bottom(track, 16, 0);
    lv_obj_set_style_radius(track, 5, 0);
    lv_obj_set_style_bg_color(track, lv_color_hex(DIVIDER_COLOR), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    if (present) {
        lv_obj_t *level = box(track);
        lv_obj_set_size(
            level, LV_MAX((COLUMN_WIDTH - 28) * st.battery_percent / 100, 10),
            10);
        lv_obj_set_style_radius(level, 5, 0);
        lv_obj_set_style_bg_color(
            level,
            lv_color_hex(solis_settings_low_power()
                             ? LOW_POWER_COLOR
                             : level_color(st.battery_percent)),
            0);
        lv_obj_set_style_bg_opa(level, LV_OPA_COVER, 0);
    }

    char left[32];
    const char *remaining = time_left(left, sizeof left);
    if (remaining[0]) {
        lv_obj_set_style_margin_bottom(track, 8, 0);
        lv_obj_t *label =
            text(c, remaining, &lv_font_montserrat_14, SUBTLE_COLOR);
        lv_obj_set_style_margin_left(label, 14, 0);
        lv_obj_set_style_margin_bottom(label, 12, 0);
    }

    /* The last charge, its details small under it. */
    char title[32], detail[40];
    last_charge(title, sizeof title, detail, sizeof detail);
    lv_obj_t *r = row(c, NULL, 0, title, NULL, false);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_hor(r, 14, 0);
    lv_obj_set_style_pad_row(r, 2, 0);
    lv_obj_set_flex_grow(lv_obj_get_child(r, 0), 0);
    text(r, detail, &lv_font_montserrat_14, SUBTLE_COLOR);

    caption(column, "Last 8 hours");
    level_chart(column);
    usage_chart(column);

    caption(column, "Options");
    lv_obj_t *options = card(column);
    switch_in(row(options, SOLIS_ICON_BATTERY_HIGH, GOOD_COLOR,
                  "Battery percentage", NULL, false),
              solis_settings_battery_percentage(), on_battery_percentage);
    switch_in(row(options, SOLIS_ICON_BATTERY_LOW, 0xFF9F0A, "Low Power Mode",
                  NULL, false),
              solis_settings_low_power(), on_low_power);
    char after[24];
    nav_row(options, PAGE_SCREEN_TIMEOUT, SOLIS_ICON_LOCK_SIMPLE_FILL, 0x5E5CE6,
            "Auto-lock",
            timeout_name(solis_settings_screen_timeout_now(), after,
                         sizeof after));
    note(column, "Tap a bar in the charts, or slide across them, to see its "
                 "time. Battery percentage shows the charge as a number in the "
                 "battery at the top of the home screen. Low Power Mode makes "
                 "the screen half as bright, turns it off after 15 "
                 "seconds and pauses Raise to wake, until the watch charges to 80%. Auto-lock turns the "
                 "screen off when it isn't being used, which saves battery.");
}

static void on_screen_timeout(lv_event_t *e)
{
    solis_settings_set_screen_timeout((int)(intptr_t)lv_event_get_user_data(e));
    show(PAGE_SCREEN_TIMEOUT); /* redraw with the new tick */
}

static void screen_timeout_page(void)
{
    header("Auto-lock", true);
    lv_obj_t *column = list();
    lv_obj_t *options = card(column);
    for (size_t i = 0; i < solis_screen_timeout_count; i++) {
        int seconds = solis_screen_timeouts[i];
        char name[24];
        lv_obj_t *r =
            row(options, NULL, 0, timeout_name(seconds, name, sizeof name),
                NULL, false);
        if (seconds == solis_settings_screen_timeout()) {
            text(r, SOLIS_ICON_CHECK, &solis_icons_24, ACCENT_COLOR);
        }
        tap_row(r, on_screen_timeout, (void *)(intptr_t)seconds);
    }
    note(column, "With no touch or button press for this long, the screen "
                 "turns off. Everything keeps running.");
    if (solis_settings_low_power()) {
        note(column, "Low Power Mode is on: until it's off, the screen turns "
                     "off after 15 seconds, whatever is chosen here.");
    }
}

/* ---- General: date and time, after the iPhone's pages ---- */

static void general_page(void)
{
    header("General", true);
    nav_row(card(list()), PAGE_DATE_TIME, SOLIS_ICON_CLOCK, ACCENT_COLOR,
            "Date & Time", NULL);
}

/* The date and time now, in this time zone. False if the clock isn't set. */
static bool local_now(struct tm *out)
{
    int64_t epoch;
    if (!solis_platform_clock(&epoch)) {
        return false;
    }
    time_t now = (time_t)epoch;
    localtime_r(&now, out);
    return true;
}

static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

/* "31 Dec, 21:41", or "Not set". */
static const char *date_text(char *out, size_t size)
{
    struct tm now;
    if (!local_now(&now)) {
        return "Not set";
    }
    char clock[16];
    snprintf(out, size, "%d %s, %s", now.tm_mday, months[now.tm_mon],
             solis_settings_format_time(now.tm_hour, now.tm_min, true, clock,
                                        sizeof clock));
    return out;
}

static const char *zone_text(void)
{
    return solis_settings_time_zone_state() == SOLIS_ZONE_FINDING
               ? "Finding..."
               : solis_settings_time_zone_name();
}

/* refresh() redraws the page after each of these. */
static void on_24_hour(lv_event_t *e)
{
    solis_settings_set_24_hour(
        lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void on_time_auto(lv_event_t *e)
{
    solis_settings_set_time_auto(
        lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void on_zone_auto(lv_event_t *e)
{
    solis_settings_set_time_zone_auto(
        lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void date_time_page(void)
{
    header("Date & Time", true);
    lv_obj_t *column = list();
    switch_in(row(card(column), NULL, 0, "24-Hour Time", NULL, false),
              solis_settings_24_hour(), on_24_hour);

    caption(column, "Date and time");
    lv_obj_t *c = card(column);
    switch_in(row(c, NULL, 0, "Set automatically", NULL, false),
              solis_settings_time_auto(), on_time_auto);
    char date[32];
    lv_obj_t *now = row(c, NULL, 0, "Now", date_text(date, sizeof date),
                        !solis_settings_time_auto());
    lv_obj_set_style_max_width(
        lv_obj_get_child(now, solis_settings_time_auto() ? -1 : -2), 190, 0);
    if (!solis_settings_time_auto()) {
        tap_row(now, on_open, (void *)(intptr_t)PAGE_SET_TIME);
    }

    caption(column, "Time zone");
    c = card(column);
    switch_in(row(c, NULL, 0, "Set automatically", NULL, false),
              solis_settings_time_zone_auto(), on_zone_auto);
    lv_obj_t *where = row(c, NULL, 0, "Time zone", zone_text(),
                          !solis_settings_time_zone_auto());
    if (!solis_settings_time_zone_auto()) {
        tap_row(where, on_open, (void *)(intptr_t)PAGE_TIME_ZONE);
    }

    solis_zone_state_t state = solis_settings_time_zone_state();
    if (state == SOLIS_ZONE_NO_WIFI) {
        note(column, "The time zone is found once Wi-Fi is connected.");
    } else if (state == SOLIS_ZONE_FAILED) {
        note(column, "Couldn't find the time zone. It will try again.");
    }
    note(column, "Both use Wi-Fi. To find the time zone, the watch asks "
                 "ipinfo.io, which sees its internet address. A time set by "
                 "hand is lost when the watch powers off.");
}

/* Setting the clock by hand: a wheel for each part. */
static struct {
    lv_obj_t *hour, *minute, *half, *day, *month, *year; /* half: AM/PM */
} wheels;
#define FIRST_YEAR 2025 /* before it, the clock counts as not set */
#define YEARS 25

static lv_obj_t *wheel(lv_obj_t *parent, const char *options, int selected,
                       int32_t width)
{
    lv_obj_t *roller = lv_roller_create(parent);
    lv_roller_set_options(roller, options, LV_ROLLER_MODE_NORMAL);
    lv_obj_set_style_bg_opa(roller, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(roller, 0, 0);
    lv_obj_set_style_text_font(roller, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(roller, lv_color_hex(SUBTLE_COLOR), 0);
    lv_obj_set_style_text_line_space(roller, 16, 0);
    lv_obj_set_style_bg_color(roller, lv_color_hex(DIVIDER_COLOR),
                              LV_PART_SELECTED);
    lv_obj_set_style_text_font(roller, &lv_font_montserrat_24,
                               LV_PART_SELECTED);
    lv_obj_set_style_text_color(roller, lv_color_hex(TEXT_COLOR),
                                LV_PART_SELECTED);
    lv_roller_set_visible_row_count(roller, 3);
    lv_roller_set_selected(roller, (uint32_t)selected, LV_ANIM_OFF);
    lv_obj_set_width(roller, width);
    /* At either end it stops, and doesn't scroll the page. */
    lv_obj_remove_flag(roller, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    return roller;
}

/* A wheel of numbers, each with at least `digits` digits. */
static lv_obj_t *number_wheel(lv_obj_t *parent, int first, int count,
                              int digits, int selected, int32_t width)
{
    char options[60 * 3 + 1];
    size_t n = 0;
    for (int i = 0; i < count; i++) {
        n += (size_t)snprintf(options + n, sizeof options - n, "%s%0*d",
                              i ? "\n" : "", digits, first + i);
    }
    return wheel(parent, options, LV_CLAMP(0, selected - first, count - 1),
                 width);
}

static lv_obj_t *wheel_card(lv_obj_t *column)
{
    lv_obj_t *c = card(column);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    return c;
}

static int days_in(int month, int year) /* month 0..11 */
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return days[month] + (month == 1 && leap);
}

static void on_set_time(lv_event_t *e)
{
    (void)e;
    int hour = (int)lv_roller_get_selected(wheels.hour);
    if (wheels.half) { /* 12, 1, 2 ... 11 */
        hour += lv_roller_get_selected(wheels.half) ? 12 : 0;
    }
    int month = (int)lv_roller_get_selected(wheels.month);
    int year = FIRST_YEAR + (int)lv_roller_get_selected(wheels.year);
    int day = (int)lv_roller_get_selected(wheels.day) + 1;
    struct tm local = {.tm_hour = hour,
                       .tm_min = (int)lv_roller_get_selected(wheels.minute),
                       .tm_mday = LV_MIN(day, days_in(month, year)),
                       .tm_mon = month,
                       .tm_year = year - 1900,
                       .tm_isdst = -1};
    solis_platform_set_clock((int64_t)mktime(&local));
    show(PAGE_DATE_TIME);
}

static void set_time_page(void)
{
    header("Set time", true);
    lv_obj_t *column = list();
    struct tm now;
    if (!local_now(&now)) {
        now = (struct tm){.tm_hour = 12, .tm_mday = 1, .tm_year = 2027 - 1900};
    }

    lv_obj_t *c = wheel_card(column);
    if (solis_settings_24_hour()) {
        wheels.hour = number_wheel(c, 0, 24, 2, now.tm_hour, 90);
        wheels.minute = number_wheel(c, 0, 60, 2, now.tm_min, 90);
        wheels.half = NULL;
    } else {
        wheels.hour = wheel(c, "12\n1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11",
                            now.tm_hour % 12, 90);
        wheels.minute = number_wheel(c, 0, 60, 2, now.tm_min, 90);
        wheels.half = wheel(c, "AM\nPM", now.tm_hour / 12, 90);
    }

    c = wheel_card(column);
    wheels.day = number_wheel(c, 1, 31, 1, now.tm_mday, 80);
    wheels.month = wheel(c,
                         "Jan\nFeb\nMar\nApr\nMay\nJun\nJul\nAug\nSep\n"
                         "Oct\nNov\nDec",
                         now.tm_mon, 100);
    wheels.year =
        number_wheel(c, FIRST_YEAR, YEARS, 4, now.tm_year + 1900, 110);

    action_row(card(column), "Set", ACCENT_COLOR, on_set_time);
}

static void on_time_zone(lv_event_t *e)
{
    solis_settings_set_time_zone((size_t)(intptr_t)lv_event_get_user_data(e));
    show(PAGE_TIME_ZONE); /* redraw with the new tick */
}

static const char *region; /* whose cities are shown: "America" */

static void on_region(lv_event_t *e)
{
    region = lv_event_get_user_data(e);
    show(PAGE_CITIES);
}

static void on_city(lv_event_t *e)
{
    solis_settings_set_city(lv_event_get_user_data(e));
    show(PAGE_TIME_ZONE);
}

static void time_zone_page(void)
{
    header("Time zone", true);
    lv_obj_t *column = list();

    caption(column, "Current");
    lv_obj_t *current_card = card(column);
    row(current_card, SOLIS_ICON_GLOBE, 0x30D158,
        solis_settings_time_zone_name(), NULL, false);
    char date[32];
    wide_value(row(current_card, NULL, 0, "Now", date_text(date, sizeof date),
                   false));

    caption(column, "Common time zones");
    lv_obj_t *options = card(column);
    for (size_t i = 0; i < solis_time_zone_count; i++) {
        bool selected = i == solis_settings_time_zone();
        lv_obj_t *r =
            row(options, NULL, 0, solis_time_zones[i].name, NULL, false);
        if (selected) {
            text(r, SOLIS_ICON_CHECK, &solis_icons_24, ACCENT_COLOR);
        }
        tap_row(r, on_time_zone, (void *)(intptr_t)i);
    }

    caption(column, "By city");
    static const char *const regions[] = {
        "Africa",   "America",   "Antarctica", "Arctic", "Asia",
        "Atlantic", "Australia", "Europe",     "Indian", "Pacific"};
    options = card(column);
    for (size_t i = 0; i < sizeof regions / sizeof regions[0]; i++) {
        tap_row(row(options, NULL, 0, regions[i], NULL, true), on_region,
                (void *)regions[i]);
    }
}

/* Up to 144 rows, so they're light: one label each. */
static void cities_page(void)
{
    header(region, true);
    lv_obj_t *c = card(list());
    size_t n = strlen(region);
    for (size_t i = 0; i < solis_city_count; i++) {
        const solis_city_t *city = &solis_cities[i];
        if (!city->listed || strncmp(city->name, region, n) != 0 ||
            city->name[n] != '/') {
            continue;
        }
        char name[SOLIS_CITY_MAX + 1];
        snprintf(name, sizeof name, "%s", city->name + n + 1);
        for (char *p = name; *p; p++) {
            *p = *p == '_' ? ' ' : *p;
        }
        lv_obj_t *r = text(c, name, &lv_font_montserrat_16,
                           strcmp(city->name, solis_settings_city()) == 0
                               ? ACCENT_COLOR
                               : TEXT_COLOR);
        lv_obj_set_width(r, LV_PCT(100));
        lv_obj_set_style_pad_hor(r, 14, 0);
        lv_obj_set_style_pad_ver(r, 15, 0);
        lv_obj_set_style_bg_color(r, lv_color_hex(DIVIDER_COLOR),
                                  LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(r, 1, 0);
        lv_obj_set_style_border_color(r, lv_color_hex(DIVIDER_COLOR), 0);
        tap_row(r, on_city, (void *)city->name);
    }
}

/* ---- navigation ---- */

/* What a page shows that can change while it's open, as text: the page is
 * redrawn when this changes: a scan finishing, a join succeeding, the charger
 * plugged in or out. Anything a page shows that changes by itself must be here,
 * or the page goes on showing the old value. */
static void describe(page_t which, char *out, size_t size)
{
    out[0] = '\0';
    char ssid[SOLIS_WIFI_SSID_MAX + 1] = "",
                                    saved[SOLIS_WIFI_SSID_MAX + 1] = "";
    char battery[24];
    if (which == PAGE_HOME) {
        snprintf(out, size, "%s|%s", wifi_summary(ssid, sizeof ssid),
                 battery_text(battery, sizeof battery));
    } else if (which == PAGE_BATTERY) {
        solis_status_t st;
        solis_platform_status(&st);
        char title[32], detail[40], left[32];
        last_charge(title, sizeof title, detail, sizeof detail);
        snprintf(out, size, "%s|%s|%d|%d|%lu|%s|%s",
                 time_left(left, sizeof left),
                 battery_text(battery, sizeof battery), st.plugged,
                 solis_settings_low_power(),
                 (unsigned long)solis_battery_revision(), title, detail);
    } else if (which == PAGE_DATE_TIME || which == PAGE_TIME_ZONE) {
        char date[32];
        snprintf(out, size, "%s|%s|%d|%d|%d", date_text(date, sizeof date),
                 zone_text(), (int)solis_settings_time_zone_state(),
                 solis_settings_time_auto(), solis_settings_24_hour());
    } else if (which == PAGE_SCREEN_TIMEOUT) {
        snprintf(out, size, "%d", solis_settings_low_power());
    } else if (which == PAGE_DEVICE) {
        solis_network_info_t info;
        solis_platform_network(&info);
        snprintf(out, size, "%s|%s|%s|%s", wifi_summary(ssid, sizeof ssid),
                 info.ipv4, info.ipv6, battery_text(battery, sizeof battery));
    } else if (which == PAGE_WIFI_PHONE) {
        uint32_t color;
        portal_progress(out, size, &color);
        if (!solis_settings_portal()) {
            snprintf(out, size, "stopped");
        }
    } else if (which == PAGE_WIFI) {
        solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
        solis_settings_wifi_saved(saved, sizeof saved);
        size_t n = (size_t)snprintf(
            out, size, "%d|%d|%d|%s|%s", solis_settings_wifi_enabled(),
            (int)state, solis_platform_wifi_scanning(), ssid, saved);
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
}

static void refresh(lv_timer_t *timer)
{
    (void)timer;
    if (current == PAGE_WIFI_JOIN) {
        join_progress();
        return;
    }
    if (current == PAGE_WIFI_PHONE && !solis_settings_portal() &&
        strcmp(shown, "stopped") != 0) {
        show(PAGE_WIFI); /* closed by itself: joined, or timed out */
        return;
    }
    char now[sizeof shown];
    describe(current, now, sizeof now);
    if (strcmp(now, shown) != 0) {
        show(current);
    }
}

static void start_refresh(void)
{
    if (!refresh_timer) {
        refresh_timer = lv_timer_create(refresh, REFRESH_MS, NULL);
    }
}

static void stop_refresh(void)
{
    if (refresh_timer) {
        lv_timer_delete(refresh_timer);
        refresh_timer = NULL;
    }
}

static void show(page_t which)
{
    /* Redrawing the same page keeps its place in the list. */
    int32_t scroll = page && column_now && which == current
                         ? lv_obj_get_scroll_y(column_now)
                         : 0;
    if (page && current == PAGE_WIFI_PHONE && which != PAGE_WIFI_PHONE) {
        solis_settings_portal_stop(); /* the hotspot lives only while its page is shown */
    }
    if (page) {
        lv_obj_delete_async(page); /* we may be inside one of its events */
        lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
    }
    if (which != current) {
        level_picker.picked = hour_picker.picked = -1;
    }
    current = which;
    brightness_value = volume_value = NULL;
    column_now = NULL;
    join.password = join.status = NULL;
    page = box(screen);
    lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
    switch (which) {
    case PAGE_HOME:
        home_page();
        break;
    case PAGE_DEVICE:
        device_page();
        break;
    case PAGE_WIFI:
        wifi_page();
        break;
    case PAGE_WIFI_JOIN:
        join_page();
        break;
    case PAGE_WIFI_PHONE:
        phone_page();
        break;
    case PAGE_SOUND:
        sound_page();
        break;
    case PAGE_DISPLAY:
        display_page();
        break;
    case PAGE_BATTERY:
        battery_page();
        break;
    case PAGE_GENERAL:
        general_page();
        break;
    case PAGE_DATE_TIME:
        date_time_page();
        break;
    case PAGE_SET_TIME:
        set_time_page();
        break;
    case PAGE_CITIES:
        cities_page();
        break;
    case PAGE_TIME_ZONE:
        time_zone_page();
        break;
    case PAGE_SCREEN_TIMEOUT:
        screen_timeout_page();
        break;
    }
    describe(which, shown, sizeof shown);
    if (scroll && column_now) {
        lv_obj_update_layout(page);
        lv_obj_scroll_to_y(column_now, scroll, LV_ANIM_OFF);
    }
}

static void create(lv_obj_t *app_screen)
{
    screen = app_screen;
    lv_obj_set_style_bg_color(screen, lv_color_hex(BG_COLOR), 0);
    page = NULL;
    show(PAGE_HOME);
    start_refresh();
}

static void destroy(void)
{
    stop_refresh();
    solis_settings_portal_stop();
    screen = page = column_now = brightness_value = volume_value =
        NULL; /* deleted with the screen */
    join.password = join.status = NULL;
}

static void on_pause(void)
{
    stop_refresh();
    solis_settings_portal_stop(); /* not left running behind another app */
}

/* Coming back: values may have changed (another app, a reboot), so redraw.
 * The password and phone setup pages start over: no half-typed password, and
 * no hotspot left running while away. */
static void on_resume(void)
{
    show(current == PAGE_WIFI_JOIN || current == PAGE_WIFI_PHONE ? PAGE_WIFI
                                                                 : current);
    start_refresh();
}

/* The back gesture: from a page to the one above it; from the list, out of the app. */
static bool back(void)
{
    if (current == PAGE_HOME) {
        return false;
    }
    show(parent_of(current));
    return true;
}

const solis_app_t settings_app = {
    .id = "settings",
    .name = "Settings",
    .icon = SOLIS_ICON_GEAR,
    .color = 0x8E8E93,
    .create = create,
    .destroy = destroy,
    .pause = on_pause,
    .resume = on_resume,
    .back = back,
};
