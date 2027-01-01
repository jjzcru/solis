/* Settings -> Battery, after the iPhone's page, and Auto-lock. */
#include <time.h>

#include "settings_page.h"
#include "settings_ui.h"
#include "solis_battery.h"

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
const char *settings_battery_text(char *out, size_t size)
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
    lv_obj_t *b = ui_box(parent);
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
    lv_obj_t *label = ui_text(c, string, &lv_font_montserrat_14, color);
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
            ui_text(c, "On the charger", &lv_font_montserrat_14, SUBTLE_COLOR);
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

    lv_obj_t *c = ui_card(column);
    lv_obj_set_layout(c, LV_LAYOUT_NONE); /* placed by hand, not in rows */
    lv_obj_t *title =
        ui_text(c, "Battery level", &lv_font_montserrat_16, TEXT_COLOR);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 14, 12);

    lv_obj_t *picked = ui_text(c, "", &lv_font_montserrat_14, TEXT_COLOR);
    lv_obj_align(picked, LV_ALIGN_TOP_RIGHT, -14, 14);

    const int32_t left = 14, top = 48;
    lv_obj_t *chart = ui_box(c);
    lv_obj_set_pos(chart, left, top);
    lv_obj_set_size(chart, LEVEL_WIDTH, CHART_BARS_HEIGHT + 8);
    lv_obj_add_event_cb(chart, draw_levels, LV_EVENT_DRAW_MAIN, NULL);
    static const char *const lines[] = {"100%", "50%", "0%"};
    for (int i = 0; i <= 2; i++) {
        lv_obj_t *line =
            ui_text(c, lines[i], &lv_font_montserrat_14, SUBTLE_COLOR);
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

    lv_obj_t *c = ui_card(column);
    lv_obj_set_layout(c, LV_LAYOUT_NONE); /* placed by hand, not in rows */
    lv_obj_t *title =
        ui_text(c, "Usage per hour", &lv_font_montserrat_16, TEXT_COLOR);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 14, 12);
    lv_obj_t *sum = ui_text(c, "", &lv_font_montserrat_14, SUBTLE_COLOR);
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
    lv_obj_t *chart = ui_box(c);
    lv_obj_set_pos(chart, left, 40);
    lv_obj_set_size(chart, CHART_STEP * SOLIS_BATTERY_HOURS, base - 40 + 8);
    pick_from(&hour_picker, chart, sum);
}

static void on_battery_percentage(lv_event_t *e)
{
    solis_settings_set_battery_percentage(
        ui_switched_on(e));
}

static void on_low_power(lv_event_t *e)
{
    /* refresh() then redraws the page: the colours and Auto-lock follow it. */
    solis_settings_set_low_power(
        ui_switched_on(e));
}

static void build_battery(lv_obj_t *column)
{
    solis_status_t st;
    solis_platform_status(&st);
    bool present = st.battery_percent >= 0;

    /* The charge now: the number, what it's doing, and a bar. */
    lv_obj_t *c = ui_card(column);
    lv_obj_t *now = ui_box(c);
    lv_obj_set_size(now, LV_PCT(100), 72);
    lv_obj_set_style_pad_hor(now, 14, 0);
    lv_obj_set_style_pad_column(now, 6, 0);
    lv_obj_set_flex_flow(now, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(now, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *number = ui_text(now, "--", &lv_font_montserrat_48, TEXT_COLOR);
    if (present) {
        lv_label_set_text_fmt(number, "%d%%", st.battery_percent);
    }
    lv_obj_set_flex_grow(number, 1);
    if (st.charging) {
        ui_text(now, SOLIS_ICON_LIGHTNING_FILL, &solis_icons_16, GOOD_COLOR);
    }
    ui_text(now,
         !present                                  ? "No battery"
         : st.charging                             ? "Charging"
         : st.plugged && st.battery_percent == 100 ? "Fully charged"
         : st.plugged                              ? "Plugged in"
                                                   : "On battery",
         &lv_font_montserrat_16, SUBTLE_COLOR);

    lv_obj_t *track = ui_box(c);
    lv_obj_set_size(track, COLUMN_WIDTH - 28, 10);
    lv_obj_set_style_margin_left(track, 14, 0);
    lv_obj_set_style_margin_bottom(track, 16, 0);
    lv_obj_set_style_radius(track, 5, 0);
    lv_obj_set_style_bg_color(track, lv_color_hex(DIVIDER_COLOR), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    if (present) {
        lv_obj_t *level = ui_box(track);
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
            ui_text(c, remaining, &lv_font_montserrat_14, SUBTLE_COLOR);
        lv_obj_set_style_margin_left(label, 14, 0);
        lv_obj_set_style_margin_bottom(label, 12, 0);
    }

    /* The last charge, its details small under it. */
    char title[32], detail[40];
    last_charge(title, sizeof title, detail, sizeof detail);
    lv_obj_t *r = ui_row(c, NULL, 0, title, NULL, false);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_hor(r, 14, 0);
    lv_obj_set_style_pad_row(r, 2, 0);
    lv_obj_set_flex_grow(lv_obj_get_child(r, 0), 0);
    ui_text(r, detail, &lv_font_montserrat_14, SUBTLE_COLOR);

    ui_caption(column, "Last 8 hours");
    level_chart(column);
    usage_chart(column);

    ui_caption(column, "Options");
    lv_obj_t *options = ui_card(column);
    ui_switch_row(options, SOLIS_ICON_BATTERY_HIGH, GOOD_COLOR, "Battery percentage", solis_settings_battery_percentage(), on_battery_percentage);
    ui_switch_row(options, SOLIS_ICON_BATTERY_LOW, 0xFF9F0A, "Low Power Mode", solis_settings_low_power(), on_low_power);
    static const settings_page_t *const auto_lock[] = {
        &settings_auto_lock_page};
    settings_rows(options, auto_lock, SETTINGS_COUNT(auto_lock));
    ui_note(column, "Tap a bar in the charts, or slide across them, to see its "
                 "time. Battery percentage shows the charge as a number in the "
                 "battery at the top of the home screen. Low Power Mode makes "
                 "the screen half as bright, turns it off after 15 "
                 "seconds and pauses Raise to wake, until the watch charges to 80%. Auto-lock turns the "
                 "screen off when it isn't being used, which saves battery.");
}

static void on_screen_timeout(lv_event_t *e)
{
    solis_settings_set_screen_timeout(ui_picked(e));
    settings_show(&settings_auto_lock_page); /* redraw with the new tick */
}

static void build_auto_lock(lv_obj_t *column)
{
    lv_obj_t *options = ui_card(column);
    for (size_t i = 0; i < solis_screen_timeout_count; i++) {
        int seconds = solis_screen_timeouts[i];
        char name[24];
        ui_option(options, NULL, 0, timeout_name(seconds, name, sizeof name),
                  seconds == solis_settings_screen_timeout(), on_screen_timeout,
                  seconds);
    }
    ui_note(column, "With no touch or button press for this long, the screen "
                 "turns off. Everything keeps running.");
    if (solis_settings_low_power()) {
        ui_note(column, "Low Power Mode is on: until it's off, the screen turns "
                     "off after 15 seconds, whatever is chosen here.");
    }
}

/* ---- the pages ---- */

static void describe_battery(char *out, size_t size)
{
    char battery[24];
    solis_status_t st;
    solis_platform_status(&st);
    char title[32], detail[40], left[32];
    last_charge(title, sizeof title, detail, sizeof detail);
    snprintf(out, size, "%s|%s|%d|%d|%lu|%s|%s",
             time_left(left, sizeof left),
             settings_battery_text(battery, sizeof battery), st.plugged,
             solis_settings_low_power(),
             (unsigned long)solis_battery_revision(), title, detail);
}

static const char *percent(char *out, size_t size)
{
    solis_status_t st;
    solis_platform_status(&st);
    if (st.battery_percent < 0) {
        return "None";
    }
    snprintf(out, size, "%d%%", st.battery_percent);
    return out;
}

static void unpick(void)
{
    level_picker.picked = hour_picker.picked = -1;
}

const settings_page_t settings_battery_page = {
    .name = "Battery",
    .icon = SOLIS_ICON_BATTERY_HIGH,
    .color = 0x30D158,
    .parent = &settings_home_page,
    .build = build_battery,
    .value = percent,
    .describe = describe_battery,
    .left = unpick,
};

static const char *timeout_now(char *out, size_t size)
{
    return timeout_name(solis_settings_screen_timeout_now(), out, size);
}

static void describe_auto_lock(char *out, size_t size)
{
    snprintf(out, size, "%d", solis_settings_low_power());
}

const settings_page_t settings_auto_lock_page = {
    .name = "Auto-lock",
    .icon = SOLIS_ICON_LOCK_SIMPLE_FILL,
    .color = 0x5E5CE6,
    .parent = &settings_battery_page,
    .build = build_auto_lock,
    .value = timeout_now,
    .describe = describe_auto_lock,
};
