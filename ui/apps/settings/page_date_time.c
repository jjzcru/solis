/* Settings -> General -> Date & Time, after the iPhone's page, with its pages for
 * setting the time and choosing a time zone. */
#include <time.h>

#include "settings_page.h"
#include "settings_ui.h"
#include "solis_cities.h"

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
    char clock[16], day[16];
    if (solis_settings_month_first()) {
        snprintf(day, sizeof day, "%s %d", months[now.tm_mon], now.tm_mday);
    } else {
        snprintf(day, sizeof day, "%d %s", now.tm_mday, months[now.tm_mon]);
    }
    snprintf(out, size, "%s, %s", day,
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
        ui_switched_on(e));
}

static void on_time_auto(lv_event_t *e)
{
    solis_settings_set_time_auto(
        ui_switched_on(e));
}

static void on_zone_auto(lv_event_t *e)
{
    solis_settings_set_time_zone_auto(
        ui_switched_on(e));
}

static void on_change(lv_event_t *e)
{
    settings_show(lv_event_get_user_data(e));
}

static void build_date_time(lv_obj_t *column)
{
    ui_switch_row(ui_card(column), NULL, 0, "24-Hour Time", solis_settings_24_hour(), on_24_hour);

    ui_caption(column, "Date and time");
    lv_obj_t *c = ui_card(column);
    ui_switch_row(c, NULL, 0, "Set automatically", solis_settings_time_auto(), on_time_auto);
    char date[32];
    lv_obj_t *now = ui_row(c, NULL, 0, "Now", date_text(date, sizeof date),
                        !solis_settings_time_auto());
    lv_obj_set_style_max_width(
        lv_obj_get_child(now, solis_settings_time_auto() ? -1 : -2), 190, 0);
    if (!solis_settings_time_auto()) {
        ui_tap_row(now, on_change, (void *)&settings_set_time_page);
    }

    ui_caption(column, "Time zone");
    c = ui_card(column);
    ui_switch_row(c, NULL, 0, "Set automatically", solis_settings_time_zone_auto(), on_zone_auto);
    lv_obj_t *where = ui_row(c, NULL, 0, "Time zone", zone_text(),
                          !solis_settings_time_zone_auto());
    if (!solis_settings_time_zone_auto()) {
        ui_tap_row(where, on_change, (void *)&settings_time_zone_page);
    }

    solis_zone_state_t state = solis_settings_time_zone_state();
    if (state == SOLIS_ZONE_NO_WIFI) {
        ui_note(column, "The time zone is found once Wi-Fi is connected.");
    } else if (state == SOLIS_ZONE_FAILED) {
        ui_note(column, "Couldn't find the time zone. It will try again.");
    }
    ui_note(column, "Both use Wi-Fi. To find the time zone, the watch asks "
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
    lv_obj_t *c = ui_card(column);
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
    settings_show(&settings_date_time_page);
}

static void build_set_time(lv_obj_t *column)
{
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

    ui_action_row(ui_card(column), "Set", ACCENT_COLOR, on_set_time);
}

static void on_time_zone(lv_event_t *e)
{
    solis_settings_set_time_zone((size_t)ui_picked(e));
    settings_show(&settings_time_zone_page); /* redraw with the new tick */
}

static char region[16]; /* whose cities are shown: "America" */

static void on_region(lv_event_t *e)
{
    snprintf(region, sizeof region, "%s",
             (const char *)lv_event_get_user_data(e));
    settings_show(&settings_cities_page);
}

static void on_city(lv_event_t *e)
{
    solis_settings_set_city(lv_event_get_user_data(e));
    settings_show(&settings_time_zone_page);
}

static void build_time_zone(lv_obj_t *column)
{
    ui_caption(column, "Current");
    lv_obj_t *current_card = ui_card(column);
    ui_row(current_card, SOLIS_ICON_GLOBE, 0x30D158,
        solis_settings_time_zone_name(), NULL, false);
    char date[32];
    ui_wide_value(ui_row(current_card, NULL, 0, "Now", date_text(date, sizeof date),
                   false));

    ui_caption(column, "Common time zones");
    lv_obj_t *options = ui_card(column);
    for (size_t i = 0; i < solis_time_zone_count; i++) {
        ui_option(options, NULL, 0, solis_time_zones[i].name,
                  i == solis_settings_time_zone(), on_time_zone, (int)i);
    }

    ui_caption(column, "By city");
    static const char *const regions[] = {
        "Africa",   "America",   "Antarctica", "Arctic", "Asia",
        "Atlantic", "Australia", "Europe",     "Indian", "Pacific"};
    options = ui_card(column);
    for (size_t i = 0; i < sizeof regions / sizeof regions[0]; i++) {
        ui_tap_row(ui_row(options, NULL, 0, regions[i], NULL, true), on_region,
                (void *)regions[i]);
    }
}

/* Up to 144 rows, so they're light: one label each. */
static void build_cities(lv_obj_t *column)
{
    lv_obj_t *c = ui_card(column);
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
        lv_obj_t *r = ui_text(c, name, &lv_font_montserrat_16,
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
        ui_tap_row(r, on_city, (void *)city->name);
    }
}

/* ---- the pages ---- */

static void describe(char *out, size_t size)
{
    char date[32];
    snprintf(out, size, "%s|%s|%d|%d|%d", date_text(date, sizeof date),
             zone_text(), (int)solis_settings_time_zone_state(),
             solis_settings_time_auto(), solis_settings_24_hour());
}

const settings_page_t settings_date_time_page = {
    .name = "Date & Time",
    .icon = SOLIS_ICON_CLOCK,
    .color = 0x0A84FF,
    .parent = &settings_general_page,
    .build = build_date_time,
    .describe = describe,
};

const settings_page_t settings_set_time_page = {
    .name = "Set time",
    .parent = &settings_date_time_page,
    .build = build_set_time,
};

const settings_page_t settings_time_zone_page = {
    .name = "Time zone",
    .parent = &settings_date_time_page,
    .build = build_time_zone,
    .describe = describe,
};

const settings_page_t settings_cities_page = {
    .name = region,
    .parent = &settings_time_zone_page,
    .build = build_cities,
};
