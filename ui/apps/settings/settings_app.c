/* Settings, after ESP-Brookesia's Settings app (brookesia_app_settings): a list
 * of sections in rounded cards, each opening a page with a header and back
 * button. Adapted to the round screen: a narrower centred column, a header low
 * enough to sit inside the circle, and room at the bottom for the home gesture.
 *
 * Pages: My device, Wi-Fi, Sound, Display & brightness, Time zone. Wi-Fi and
 * Sound show as unavailable, as Brookesia does without the service, until solis
 * has those drivers. The values themselves live in solis_settings.h. */
#include "solis_app.h"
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

#define COLUMN_WIDTH 330
#define HEADER_Y 30
#define HEADER_HEIGHT 52
#define LIST_TOP (HEADER_Y + HEADER_HEIGHT + 8)
#define ROW_HEIGHT 58
#define ICON_SIZE 34
#define CARD_RADIUS 16

typedef enum { PAGE_HOME, PAGE_DEVICE, PAGE_WIFI, PAGE_SOUND, PAGE_DISPLAY, PAGE_TIME_ZONE } page_t;

static lv_obj_t *screen;
static lv_obj_t *page;
static page_t current;
static lv_obj_t *brightness_value;

static void show(page_t which);

/* ---- building blocks ---- */

static lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static lv_obj_t *text(lv_obj_t *parent, const char *string, const lv_font_t *font, uint32_t color)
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
    show(PAGE_HOME);
}

/* The header: a back button on sub-pages, and the title. */
static void header(const char *title, bool back)
{
    lv_obj_t *bar = box(page);
    lv_obj_set_size(bar, COLUMN_WIDTH, HEADER_HEIGHT);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, HEADER_Y);

    lv_obj_t *label = text(bar, title, &lv_font_montserrat_28, TEXT_COLOR);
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
        lv_obj_t *arrow = text(button, SOLIS_ICON_CARET_LEFT, &solis_icons_24, TEXT_COLOR);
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
    lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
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
    return column;
}

static void caption(lv_obj_t *column, const char *string)
{
    lv_obj_t *label = text(column, string, &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_set_width(label, COLUMN_WIDTH - 24);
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
static lv_obj_t *row(lv_obj_t *c, const char *icon, uint32_t icon_color, const char *title, const char *value,
                     bool chevron)
{
    lv_obj_t *r = box(c);
    lv_obj_set_size(r, LV_PCT(100), ROW_HEIGHT);
    lv_obj_set_style_pad_hor(r, 12, 0);
    lv_obj_set_style_pad_column(r, 12, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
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

static void on_open(lv_event_t *e)
{
    show((page_t)(intptr_t)lv_event_get_user_data(e));
}

/* A row that opens a page. */
static void nav_row(lv_obj_t *c, page_t target, const char *icon, uint32_t color, const char *title,
                    const char *value)
{
    lv_obj_t *r = row(c, icon, color, title, value, true);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r, on_open, LV_EVENT_CLICKED, (void *)(intptr_t)target);
}

/* ---- pages ---- */

static void home_page(void)
{
    header("Settings", false);
    lv_obj_t *column = list();

    nav_row(card(column), PAGE_DEVICE, SOLIS_ICON_WATCH, 0x5E5CE6, "My device", solis_platform_name());

    char percent[8];
    lv_snprintf(percent, sizeof percent, "%d%%", solis_settings_brightness());
    lv_obj_t *main_card = card(column);
    nav_row(main_card, PAGE_WIFI, SOLIS_ICON_WIFI_HIGH, ACCENT_COLOR, "Wi-Fi", "Unavailable");
    nav_row(main_card, PAGE_SOUND, SOLIS_ICON_SPEAKER_HIGH, 0xFF375F, "Sound", "Unavailable");
    nav_row(main_card, PAGE_DISPLAY, SOLIS_ICON_SUN, 0xFF9F0A, "Display & brightness", percent);
    nav_row(main_card, PAGE_TIME_ZONE, SOLIS_ICON_GLOBE, 0x30D158, "Time zone",
            solis_time_zones[solis_settings_time_zone()].name);
}

static void device_page(void)
{
    header("My device", true);
    lv_obj_t *column = list();

    /* A hero card: the device and the board it runs on. */
    lv_obj_t *hero = card(column);
    lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(hero, 14, 0);
    lv_obj_set_style_pad_row(hero, 4, 0);
    text(hero, SOLIS_ICON_WATCH, &solis_icons_48, TEXT_COLOR);
    text(hero, "Solis", &lv_font_montserrat_28, TEXT_COLOR);
    lv_obj_t *board = text(hero, "Waveshare ESP32-S3\nTouch AMOLED 1.75\"", &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_set_style_text_align(board, LV_TEXT_ALIGN_CENTER, 0);

    caption(column, "System");
    lv_obj_t *system = card(column);
    row(system, NULL, 0, "Platform", solis_platform_name(), false);
    row(system, NULL, 0, "Firmware", solis_platform_version(), false);
    char lvgl[16];
    lv_snprintf(lvgl, sizeof lvgl, "%d.%d.%d", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
    row(system, NULL, 0, "LVGL", lvgl, false);
    char apps[8];
    lv_snprintf(apps, sizeof apps, "%d", (int)solis_app_count);
    row(system, NULL, 0, "Apps", apps, false);

    caption(column, "Status");
    lv_obj_t *status = card(column);
    uint32_t free_kb, total_kb;
    char memory[32] = "Unavailable";
    if (solis_platform_memory(&free_kb, &total_kb)) {
        lv_snprintf(memory, sizeof memory, "%lu of %lu KB", (unsigned long)free_kb, (unsigned long)total_kb);
    }
    row(status, NULL, 0, "Free memory", memory, false);
    uint32_t s = lv_tick_get() / 1000;
    char uptime[24];
    lv_snprintf(uptime, sizeof uptime, "%02lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60),
                (unsigned long)(s % 60));
    row(status, NULL, 0, "Uptime", uptime, false);
    solis_status_t st;
    solis_platform_status(&st);
    char battery[16] = "Unavailable";
    if (st.battery_percent >= 0) {
        lv_snprintf(battery, sizeof battery, "%d%%%s", st.battery_percent, st.charging ? ", charging" : "");
    }
    row(status, NULL, 0, "Battery", battery, false);
}

/* Wi-Fi and Sound: shown, as Brookesia shows a page whose service is missing. */
static void unavailable_page(const char *title, const char *icon, uint32_t color, const char *why)
{
    header(title, true);
    lv_obj_t *column = list();
    lv_obj_t *c = card(column);
    lv_obj_t *r = row(c, icon, color, title, "Unavailable", false);
    lv_obj_set_style_opa(r, LV_OPA_50, 0);
    lv_obj_t *note = text(column, why, &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_set_width(note, COLUMN_WIDTH - 24);
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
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

static void display_page(void)
{
    header("Display", true);
    lv_obj_t *column = list();

    caption(column, "Brightness");
    lv_obj_t *c = card(column);
    lv_obj_t *top = row(c, SOLIS_ICON_SUN, 0xFF9F0A, "Screen brightness", "", false);
    brightness_value = lv_obj_get_child(top, -1);
    lv_label_set_text_fmt(brightness_value, "%d%%", solis_settings_brightness());

    lv_obj_t *slider_row = box(c);
    lv_obj_set_size(slider_row, LV_PCT(100), ROW_HEIGHT);
    lv_obj_set_style_pad_hor(slider_row, 16, 0);
    lv_obj_set_style_pad_column(slider_row, 12, 0);
    lv_obj_set_flex_flow(slider_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(slider_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    text(slider_row, SOLIS_ICON_SUN_DIM, &solis_icons_16, SUBTLE_COLOR);
    lv_obj_t *slider = lv_slider_create(slider_row);
    lv_obj_set_flex_grow(slider, 1);
    lv_obj_set_height(slider, 10);
    lv_slider_set_range(slider, 5, 100);
    lv_slider_set_value(slider, solis_settings_brightness(), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, lv_color_hex(DIVIDER_COLOR), LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(ACCENT_COLOR), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(TEXT_COLOR), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 6, LV_PART_KNOB);
    lv_obj_add_event_cb(slider, on_brightness, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(slider, on_brightness, LV_EVENT_RELEASED, NULL);
    text(slider_row, SOLIS_ICON_SUN, &solis_icons_24, SUBTLE_COLOR);

    caption(column, "Appearance");
    lv_obj_t *appearance = card(column);
    row(appearance, SOLIS_ICON_MOON, 0x5E5CE6, "Theme", "Dark", false);
}

static void on_time_zone(lv_event_t *e)
{
    solis_settings_set_time_zone((size_t)(intptr_t)lv_event_get_user_data(e));
    show(PAGE_TIME_ZONE); /* redraw with the new tick */
}

static void time_zone_page(void)
{
    header("Time zone", true);
    lv_obj_t *column = list();

    const solis_time_zone_t *now = &solis_time_zones[solis_settings_time_zone()];
    caption(column, "Current");
    lv_obj_t *current_card = card(column);
    row(current_card, SOLIS_ICON_GLOBE, 0x30D158, now->name, NULL, false);
    solis_status_t st;
    solis_platform_status(&st);
    char clock[24] = "Not set";
    if (st.time_valid) {
        lv_snprintf(clock, sizeof clock, "%02d:%02d", st.hour, st.minute);
    }
    row(current_card, NULL, 0, "Local time", clock, false);

    caption(column, "Common time zones");
    lv_obj_t *options = card(column);
    for (size_t i = 0; i < solis_time_zone_count; i++) {
        bool selected = i == solis_settings_time_zone();
        lv_obj_t *r = row(options, NULL, 0, solis_time_zones[i].name, NULL, false);
        if (selected) {
            text(r, SOLIS_ICON_CHECK, &solis_icons_24, ACCENT_COLOR);
        }
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, on_time_zone, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
}

/* ---- navigation ---- */

static void show(page_t which)
{
    if (page) {
        lv_obj_delete_async(page); /* we may be inside one of its events */
        lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
    }
    current = which;
    brightness_value = NULL;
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
        unavailable_page("Wi-Fi", SOLIS_ICON_WIFI_HIGH, ACCENT_COLOR,
                         "Solis can't use Wi-Fi yet. Scanning, connecting and network time come with the Wi-Fi driver.");
        break;
    case PAGE_SOUND:
        unavailable_page("Sound", SOLIS_ICON_SPEAKER_HIGH, 0xFF375F,
                         "Solis can't play sound yet. Volume and mute come with the speaker driver.");
        break;
    case PAGE_DISPLAY:
        display_page();
        break;
    case PAGE_TIME_ZONE:
        time_zone_page();
        break;
    }
}

static void create(lv_obj_t *app_screen)
{
    screen = app_screen;
    lv_obj_set_style_bg_color(screen, lv_color_hex(BG_COLOR), 0);
    page = NULL;
    show(PAGE_HOME);
}

static void destroy(void)
{
    screen = page = brightness_value = NULL; /* deleted with the screen */
}

/* Coming back: values may have changed (another app, a reboot), so redraw. */
static void resume(void)
{
    show(current);
}

/* The back gesture: from a page to the list; from the list, out of the app. */
static bool back(void)
{
    if (current == PAGE_HOME) {
        return false;
    }
    show(PAGE_HOME);
    return true;
}

const solis_app_t settings_app = {
    .id = "settings",
    .name = "Settings",
    .icon = SOLIS_ICON_GEAR,
    .color = 0x8E8E93,
    .create = create,
    .destroy = destroy,
    .resume = resume,
    .back = back,
};
