/* Home: a status bar over pages of app icons, in Brookesia's dark style.
 * Brookesia's sizes (140 px cells, 98 px icons pressed to 88, 16 px labels,
 * 12 px page dots with a 40 px active pill 30 px from the bottom) are kept;
 * the grid is 2 x 2 per page so it fits inside the round screen. */
#include "launcher_internal.h"
#include "solis_platform.h"
#include "solis_settings.h"
#include "solis_ui.h"

#define STATUS_BAR_HEIGHT 64
#define GRID_COLUMNS 2
#define GRID_ROWS 2
#define ICONS_PER_PAGE (GRID_COLUMNS * GRID_ROWS)
#define CELL_SIZE 140
#define CELL_PAD 10
#define ICON_SIZE 98
#define ICON_PRESSED_SIZE 88
#define ICON_RADIUS 26
#define PAGE_HEIGHT (SOLIS_SCREEN_SIZE - STATUS_BAR_HEIGHT - 56)
#define DOT_SIZE 12
#define DOT_ACTIVE_WIDTH 40
#define DOTS_BOTTOM_OFFSET 30

static lv_obj_t *home, *status_bar;
static bool drawn_light;
static lv_obj_t *airplane_label;
static lv_obj_t *wifi_label;
static lv_obj_t *clock_label;
static lv_obj_t *moon_label; /* Do Not Disturb */
/* The battery, as on an iPhone: a body filled up to the level, and the tip on
 * its right. The number (with battery percentage on) and the bolt (charging) go
 * inside, so it takes the same space whatever it shows. */
static struct {
    lv_obj_t *whole, *fill, *content, *number, *bolt;
} gauge;
static lv_obj_t *pages;
static lv_obj_t *dots;

/* ---- status bar ---- */

static const char *wifi_icon(int level)
{
    switch (level) {
    case 0:
        return SOLIS_ICON_WIFI_SLASH;
    case 1:
        return SOLIS_ICON_WIFI_LOW;
    case 2:
        return SOLIS_ICON_WIFI_MEDIUM;
    default:
        return SOLIS_ICON_WIFI_HIGH;
    }
}

#define GAUGE_HEIGHT 18
#define GAUGE_WIDTH 34 /* just fits "100" and the bolt */

static lv_obj_t *gauge_part(lv_obj_t *parent, int32_t w, int32_t h,
                            uint32_t color)
{
    lv_obj_t *part = lv_obj_create(parent);
    lv_obj_remove_style_all(part);
    lv_obj_remove_flag(part, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(part, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(part, w, h);
    lv_obj_set_style_bg_color(part, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(part, LV_OPA_COVER, 0);
    return part;
}

static void create_gauge(lv_obj_t *bar)
{
    gauge.whole = gauge_part(bar, LV_SIZE_CONTENT, GAUGE_HEIGHT, 0);
    lv_obj_set_style_bg_opa(gauge.whole, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(gauge.whole, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(gauge.whole, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(gauge.whole, 1, 0);

    lv_obj_t *body = gauge_part(gauge.whole, GAUGE_WIDTH, GAUGE_HEIGHT, 0x98989D);
    lv_obj_set_style_radius(body, 6, 0);
    lv_obj_set_style_clip_corner(body, true, 0);
    lv_obj_t *tip = gauge_part(gauge.whole, 2, 6, 0x98989D);
    lv_obj_set_style_radius(tip, 1, 0);

    gauge.fill = gauge_part(body, 0, GAUGE_HEIGHT, 0xFFFFFF);
    lv_obj_t *content = gauge_part(body, LV_PCT(100), LV_PCT(100), 0);
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
    gauge.content = content;
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(content, -1, 0); /* the bolt has blank sides */
    gauge.number = lv_label_create(content);
    lv_obj_set_style_text_font(gauge.number, &lv_font_montserrat_14, 0);
    lv_label_set_text(gauge.number, "");
    gauge.bolt = lv_label_create(content);
    lv_label_set_text(gauge.bolt, SOLIS_ICON_LIGHTNING_FILL);
}

static void refresh_gauge(int percent, bool charging, bool as_number)
{
    lv_obj_set_width(gauge.fill, GAUGE_WIDTH * percent / 100);
    bool plain = !solis_settings_low_power() && !charging && percent > 20;
    bool light = solis_settings_light();
    lv_obj_set_style_bg_color(
        gauge.fill,
        lv_color_hex(solis_settings_low_power() ? 0xFFD60A
                     : charging                 ? 0x30D158
                     : percent <= 20            ? 0xFF453A
                     : light                    ? 0x3A3A3C
                                                : 0xFFFFFF),
        0);
    /* Readable on the body and on the fill. */
    lv_obj_set_style_text_color(
        gauge.content, lv_color_hex(plain && light ? 0xFFFFFF : 0x000000), 0);
    lv_label_set_text_fmt(gauge.number, "%d", percent);
    lv_obj_set_flag(gauge.number, LV_OBJ_FLAG_HIDDEN, !as_number);
    lv_obj_set_flag(gauge.bolt, LV_OBJ_FLAG_HIDDEN, !charging);
    /* Small beside the number, larger on its own. */
    lv_obj_set_style_text_font(
        gauge.bolt, as_number ? &solis_icons_12 : &solis_icons_16, 0);
}

static void update_dots(void);

/* Home is built once, so a change of appearance repaints it. */
static void paint(void)
{
    drawn_light = solis_settings_light();
    lv_obj_set_style_bg_color(home, lv_color_hex(LAUNCHER_BG_COLOR), 0);
    lv_obj_set_style_text_color(home, lv_color_hex(LAUNCHER_TEXT_COLOR), 0);
    lv_obj_set_style_bg_color(status_bar, lv_color_hex(LAUNCHER_BAR_COLOR), 0);
    if (dots) {
        update_dots();
    }
}

void launcher_home_refresh_status(void)
{
    if (drawn_light != solis_settings_light()) {
        paint();
    }
    solis_status_t status;
    solis_platform_status(&status);

    if (status.time_valid) {
        char now[16];
        lv_label_set_text(clock_label, solis_settings_format_time(
                                           status.hour, status.minute, false,
                                           now, sizeof now));
    } else {
        lv_label_set_text(clock_label, "--:--");
    }

    bool present = status.battery_percent >= 0;
    lv_obj_set_flag(gauge.whole, LV_OBJ_FLAG_HIDDEN, !present);
    if (present) {
        refresh_gauge(status.battery_percent, status.charging,
                      solis_settings_battery_percentage());
    }

    lv_obj_set_flag(airplane_label, LV_OBJ_FLAG_HIDDEN,
                    !solis_settings_airplane());
    lv_obj_set_flag(moon_label, LV_OBJ_FLAG_HIDDEN, !solis_settings_dnd_now());
    if (status.wifi_level < 0) {
        lv_obj_add_flag(wifi_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(wifi_label, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(wifi_label, wifi_icon(status.wifi_level));
    }
}

/* One side of the clock. Both sides share the bar equally, whatever they hold,
 * which keeps the clock in the middle; their content sits next to the clock. */
static lv_obj_t *create_bar_side(lv_obj_t *bar, lv_flex_align_t align)
{
    lv_obj_t *side = lv_obj_create(bar);
    lv_obj_remove_style_all(side);
    lv_obj_remove_flag(side, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(side, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_height(side, LV_PCT(100));
    lv_obj_set_flex_grow(side, 1);
    lv_obj_set_flex_flow(side, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(side, align, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    return side;
}

static void create_status_bar(lv_obj_t *screen)
{
    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_remove_style_all(bar);
    status_bar = bar;
    lv_obj_set_size(bar, LV_PCT(100), STATUS_BAR_HEIGHT);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    /* The bar's top is hidden by the round screen, so its content sits low and centred. */
    lv_obj_set_style_pad_top(bar, 22, 0);
    lv_obj_set_style_pad_column(bar, 12, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *left = create_bar_side(bar, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(left, 6, 0);
    airplane_label = lv_label_create(left);
    lv_obj_set_style_text_font(airplane_label, &solis_icons_24, 0);
    lv_label_set_text(airplane_label, SOLIS_ICON_AIRPLANE);
    wifi_label = lv_label_create(left);
    lv_obj_set_style_text_font(wifi_label, &solis_icons_24, 0);

    clock_label = lv_label_create(bar);
    lv_obj_set_style_text_font(clock_label, &lv_font_montserrat_24, 0);

    lv_obj_t *right = create_bar_side(bar, LV_FLEX_ALIGN_START);
    /* Beside the clock, as on an iPhone. Small: with the battery after it, both
     * have to stay inside the circle. */
    lv_obj_set_style_pad_column(right, 6, 0);
    moon_label = lv_label_create(right);
    lv_obj_set_style_text_font(moon_label, &solis_icons_21, 0);
    lv_label_set_text(moon_label, SOLIS_ICON_MOON_FILL);
    create_gauge(right);

    paint();
    launcher_home_refresh_status();
}

/* ---- app icons ---- */

static void on_icon_event(lv_event_t *e)
{
    lv_obj_t *cell = lv_event_get_current_target(e);
    lv_obj_t *icon = lv_obj_get_child(cell, 0);
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        lv_obj_set_size(icon, ICON_PRESSED_SIZE, ICON_PRESSED_SIZE);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        lv_obj_set_size(icon, ICON_SIZE, ICON_SIZE);
        break;
    case LV_EVENT_CLICKED:
        solis_launcher_open(lv_event_get_user_data(e));
        break;
    default:
        break;
    }
}

static void create_icon(lv_obj_t *page, const solis_app_t *app)
{
    lv_obj_t *cell = lv_obj_create(page);
    lv_obj_remove_style_all(cell);
    lv_obj_set_size(cell, CELL_SIZE, CELL_SIZE);
    lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(cell, 10, 0);
    lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(cell, on_icon_event, LV_EVENT_ALL, (void *)app);

    lv_obj_t *icon = lv_obj_create(cell);
    lv_obj_remove_style_all(icon);
    lv_obj_set_size(icon, ICON_SIZE, ICON_SIZE);
    lv_obj_set_style_radius(icon, ICON_RADIUS, 0);
    lv_obj_set_style_bg_color(icon, lv_color_hex(app->color), 0);
    lv_obj_set_style_bg_opa(icon, LV_OPA_COVER, 0);
    lv_obj_remove_flag(icon, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *symbol = lv_label_create(icon);
    lv_obj_set_style_text_font(symbol, &solis_icons_48, 0);
    lv_obj_set_style_text_color(symbol, lv_color_white(), 0);
    lv_label_set_text(symbol, app->icon);
    lv_obj_center(symbol);

    lv_obj_t *name = lv_label_create(cell);
    lv_obj_set_style_text_font(name, &lv_font_montserrat_16, 0);
    lv_label_set_text(name, app->name);
}

/* ---- pages and dots ---- */

static void update_dots(void)
{
    uint32_t count = lv_obj_get_child_count(dots);
    int32_t page = (lv_obj_get_scroll_x(pages) + SOLIS_SCREEN_SIZE / 2) /
                   SOLIS_SCREEN_SIZE;
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *dot = lv_obj_get_child(dots, (int32_t)i);
        bool active = (int32_t)i == page;
        lv_obj_set_size(dot, active ? DOT_ACTIVE_WIDTH : DOT_SIZE, DOT_SIZE);
        lv_obj_set_style_bg_color(
            dot, lv_color_hex(active ? LAUNCHER_TEXT_COLOR : 0xC6C6C6), 0);
    }
}

static void on_pages_scrolled(lv_event_t *e)
{
    (void)e;
    update_dots();
}

static lv_obj_t *create_page(void)
{
    lv_obj_t *page = lv_obj_create(pages);
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, SOLIS_SCREEN_SIZE, PAGE_HEIGHT);
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    /* Narrow the wrap width so exactly GRID_COLUMNS cells fit per row. */
    int32_t side = (SOLIS_SCREEN_SIZE - GRID_COLUMNS * CELL_SIZE -
                    (GRID_COLUMNS - 1) * CELL_PAD) /
                   2;
    lv_obj_set_style_pad_hor(page, side, 0);
    lv_obj_set_style_pad_row(page, CELL_PAD, 0);
    lv_obj_set_style_pad_column(page, CELL_PAD, 0);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *dot = lv_obj_create(dots);
    lv_obj_remove_style_all(dot);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    return page;
}

lv_obj_t *launcher_home_create(void)
{
    lv_obj_t *screen =
        launcher_screen_create(LAUNCHER_BG_COLOR, LAUNCHER_TEXT_COLOR);
    home = screen;
    dots = NULL; /* of a home deleted before */
    create_status_bar(screen);

    pages = lv_obj_create(screen);
    lv_obj_remove_style_all(pages);
    lv_obj_set_size(pages, SOLIS_SCREEN_SIZE, PAGE_HEIGHT);
    lv_obj_set_pos(pages, 0, STATUS_BAR_HEIGHT);
    lv_obj_set_flex_flow(pages, LV_FLEX_FLOW_ROW);
    lv_obj_set_scroll_dir(pages, LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(pages, LV_SCROLL_SNAP_CENTER);
    lv_obj_add_flag(pages, LV_OBJ_FLAG_SCROLL_ONE);
    lv_obj_set_scrollbar_mode(pages, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(pages, on_pages_scrolled, LV_EVENT_SCROLL_END, NULL);

    dots = lv_obj_create(screen);
    lv_obj_remove_style_all(dots);
    lv_obj_set_size(dots, LV_SIZE_CONTENT, DOT_SIZE);
    lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(dots, 10, 0);
    lv_obj_align(dots, LV_ALIGN_BOTTOM_MID, 0, -DOTS_BOTTOM_OFFSET);
    lv_obj_remove_flag(dots, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *page = NULL;
    for (size_t i = 0; i < solis_app_count; i++) {
        if (i % ICONS_PER_PAGE == 0) {
            page = create_page();
        }
        create_icon(page, solis_apps[i]);
    }
    if (page == NULL) {
        create_page(); /* no apps: one empty page */
    }
    update_dots();
    return screen;
}
