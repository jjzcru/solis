/* Settings, after ESP-Brookesia's Settings app (brookesia_app_settings): a list
 * of sections in rounded cards, each opening a page with a header and back
 * button. Adapted to the round screen: a narrower centred column, a header low
 * enough to sit inside the circle, and room at the bottom for the home gesture.
 *
 * Grouped as on an iPhone: Airplane Mode, Wi-Fi (joining a network, and the
 * saved ones), Bluetooth, Battery; General (About, Storage, Date & Time,
 * Language & Region), Appearance, Action Button, Display & Brightness; Sound.
 * A page whose hardware is missing, or isn't used yet, shows as unavailable, as
 * Brookesia does without the service.
 *
 * This file shows the pages and moves between them; each is a settings_page_t
 * (settings_page.h) in a page_*.c, built from the blocks in settings_ui.h. The
 * values themselves live in solis_settings.h. */
#include "settings_page.h"
#include "settings_ui.h"

#define REFRESH_MS 400

static lv_obj_t *screen;
static lv_obj_t *root;       /* the page shown */
static lv_obj_t *column_now; /* its scrolling list, if it has one */
static const settings_page_t *current;
static lv_timer_t *refresh_timer;
static char shown[512]; /* what it was built from: its `describe` */
static bool shown_light; /* and the appearance */

static void on_back(lv_event_t *e)
{
    (void)e;
    settings_show(current->parent);
}

/* The header: a back button on sub-pages, and the title. */
static void header(const char *title, bool back)
{
    lv_obj_t *bar = ui_box(root);
    lv_obj_set_size(bar, COLUMN_WIDTH, HEADER_HEIGHT);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, HEADER_Y);

    lv_obj_t *label = ui_text(bar, title, &lv_font_montserrat_28, TEXT_COLOR);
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
            ui_text(button, SOLIS_ICON_CARET_LEFT, &solis_icons_24, TEXT_COLOR);
        lv_obj_center(arrow);
    }
}

/* The scrolling column under the header. */
static lv_obj_t *list(void)
{
    lv_obj_t *column = ui_box(root);
    lv_obj_set_size(column, COLUMN_WIDTH + 20, SOLIS_SCREEN_SIZE - UI_LIST_TOP);
    lv_obj_align(column, LV_ALIGN_TOP_MID, 0, UI_LIST_TOP);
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

/* ---- rows that open pages ---- */

static void on_open(lv_event_t *e)
{
    const settings_page_t *target = lv_event_get_user_data(e);
    if (target->opened) {
        target->opened();
    }
    settings_show(target);
}

void settings_rows(lv_obj_t *card, const settings_page_t *const *pages,
                   size_t count)
{
    for (size_t i = 0; i < count; i++) {
        const settings_page_t *p = pages[i];
        char value[40];
        ui_tap_row(ui_row(card, p->icon, p->color, p->name,
                          p->value ? p->value(value, sizeof value) : NULL,
                          true),
                   on_open, (void *)p);
    }
}

void settings_describe_rows(const settings_page_t *const *pages, size_t count,
                            char *out, size_t size)
{
    size_t n = strlen(out);
    for (size_t i = 0; i < count && n < size; i++) {
        char value[40];
        if (pages[i]->value) {
            n += (size_t)snprintf(out + n, size - n, "|%s",
                                  pages[i]->value(value, sizeof value));
        }
    }
}

/* ---- navigation ---- */

static void describe(char *out, size_t size)
{
    out[0] = '\0';
    if (current->describe) {
        current->describe(out, size);
    }
}

static void leave(void)
{
    if (current && current->left) {
        current->left();
    }
}

void settings_show(const settings_page_t *page)
{
    /* Building the same page again keeps its place in the list. */
    int32_t scroll = root && column_now && page == current
                         ? lv_obj_get_scroll_y(column_now)
                         : 0;
    if (root) {
        if (page != current) {
            leave();
        }
        lv_obj_delete_async(root); /* we may be inside one of its events */
        lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);
    }
    current = page;
    column_now = NULL;
    lv_obj_set_style_bg_color(screen, lv_color_hex(BG_COLOR), 0);
    root = ui_box(screen);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    header(page->title ? page->title : page->name, page->parent != NULL);
    page->build(page->bare ? root : list());
    describe(shown, sizeof shown);
    shown_light = solis_settings_light();
    if (scroll && column_now) {
        lv_obj_update_layout(root);
        lv_obj_scroll_to_y(column_now, scroll, LV_ANIM_OFF);
    }
}

static void refresh(lv_timer_t *timer)
{
    (void)timer;
    if (current->update) {
        current->update(); /* may show another page */
    }
    char now[sizeof shown];
    describe(now, sizeof now);
    /* A change of appearance waits where something half done would be lost: what's
     * being typed, or a wheel being turned. */
    bool repaint =
        shown_light != solis_settings_light() && !current->starts_over;
    if (repaint || strcmp(now, shown) != 0) {
        settings_show(current);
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

/* ---- the app ---- */

static void create(lv_obj_t *app_screen)
{
    screen = app_screen;
    root = NULL;
    settings_show(&settings_home_page);
    start_refresh();
}

static void on_pause(void)
{
    stop_refresh();
    leave();
}

static void destroy(void)
{
    on_pause();
    screen = root = column_now = NULL; /* deleted with the screen */
    current = NULL;
}

/* Coming back: values may have changed (another app, a reboot), so redraw. */
static void on_resume(void)
{
    settings_show(current->starts_over ? current->parent : current);
    start_refresh();
}

/* The back gesture: from a page to the one above it; from the menu, out of the
 * app. */
static bool back(void)
{
    if (!current->parent) {
        return false;
    }
    settings_show(current->parent);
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
