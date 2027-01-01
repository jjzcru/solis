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

static lv_obj_t *wifi_label;
static lv_obj_t *clock_label;
static lv_obj_t *battery_label; /* the icon, or the number */
static lv_obj_t *bolt_label;    /* beside the number, while charging */
static lv_obj_t *pages;
static lv_obj_t *dots;

/* ---- status bar ---- */

static const char *battery_icon(int percent, bool charging)
{
    if (charging) {
        return SOLIS_ICON_BATTERY_CHARGING;
    }
    if (percent >= 90) {
        return SOLIS_ICON_BATTERY_FULL;
    }
    if (percent >= 65) {
        return SOLIS_ICON_BATTERY_HIGH;
    }
    if (percent >= 40) {
        return SOLIS_ICON_BATTERY_MEDIUM;
    }
    if (percent >= 15) {
        return SOLIS_ICON_BATTERY_LOW;
    }
    return SOLIS_ICON_BATTERY_EMPTY;
}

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

void launcher_home_refresh_status(void)
{
    solis_status_t status;
    solis_platform_status(&status);

    if (status.time_valid) {
        lv_label_set_text_fmt(clock_label, "%02d:%02d", status.hour,
                              status.minute);
    } else {
        lv_label_set_text(clock_label, "--:--");
    }

    if (status.battery_percent < 0) {
        lv_obj_add_flag(battery_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(battery_label, LV_OBJ_FLAG_HIDDEN);
        if (solis_settings_battery_percentage()) {
            lv_obj_set_style_text_font(battery_label, &lv_font_montserrat_16,
                                       0);
            lv_label_set_text_fmt(battery_label, "%d%%",
                                  status.battery_percent);
        } else {
            lv_obj_set_style_text_font(battery_label, &solis_icons_24, 0);
            lv_label_set_text(
                battery_label,
                battery_icon(status.battery_percent, status.charging));
        }
    }
    /* The icon has its own bolt. */
    lv_obj_set_flag(bolt_label, LV_OBJ_FLAG_HIDDEN,
                    status.battery_percent < 0 || !status.charging ||
                        !solis_settings_battery_percentage());

    if (status.wifi_level < 0) {
        lv_obj_add_flag(wifi_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(wifi_label, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(wifi_label, wifi_icon(status.wifi_level));
    }
}

static void create_status_bar(lv_obj_t *screen)
{
    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, LV_PCT(100), STATUS_BAR_HEIGHT);
    lv_obj_set_style_bg_color(bar, lv_color_hex(LAUNCHER_BAR_COLOR), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    /* The bar's top is hidden by the round screen, so its content sits low and centred. */
    lv_obj_set_style_pad_top(bar, 22, 0);
    lv_obj_set_style_pad_column(bar, 12, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    wifi_label = lv_label_create(bar);
    lv_obj_set_style_text_font(wifi_label, &solis_icons_24, 0);

    clock_label = lv_label_create(bar);
    lv_obj_set_style_text_font(clock_label, &lv_font_montserrat_24, 0);

    battery_label = lv_label_create(bar);

    bolt_label = lv_label_create(bar);
    lv_obj_set_style_text_font(bolt_label, &solis_icons_16, 0);
    lv_obj_set_style_margin_left(bolt_label, -8, 0); /* close to the number */
    lv_label_set_text(bolt_label, SOLIS_ICON_LIGHTNING_FILL);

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
            dot, lv_color_hex(active ? 0xFFFFFF : 0xC6C6C6), 0);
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
    lv_obj_t *screen = launcher_screen_create(LAUNCHER_BG_COLOR);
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
