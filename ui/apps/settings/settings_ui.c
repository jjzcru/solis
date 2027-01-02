#include "settings_page.h"
#include "settings_ui.h"

#define ROW_HEIGHT 58
#define ICON_SIZE 34
#define CARD_RADIUS 16
#define SECTION_GAP 14 /* on top of the 10 between everything in a column */

lv_obj_t *ui_box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

lv_obj_t *ui_text(lv_obj_t *parent, const char *string,
                      const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, string);
    return label;
}

/* On what introduces the card after it: a caption, or a note that opens the
 * page. */
#define INTRODUCES LV_OBJ_FLAG_USER_1

/* Sets a new section apart from the one before. */
static void start_section(lv_obj_t *obj)
{
    if (lv_obj_get_index(obj) > 0) {
        lv_obj_set_style_margin_top(obj, SECTION_GAP, 0);
    }
}

static lv_obj_t *small_text(lv_obj_t *column, const char *string)
{
    lv_obj_t *label =
        ui_text(column, string, &lv_font_montserrat_14, SUBTLE_COLOR);
    lv_obj_set_width(label, COLUMN_WIDTH - 24);
    return label;
}

lv_obj_t *ui_caption(lv_obj_t *column, const char *string)
{
    lv_obj_t *label = small_text(column, string);
    lv_obj_add_flag(label, INTRODUCES);
    start_section(label);
    return label;
}

void ui_note(lv_obj_t *column, const char *string)
{
    lv_obj_t *label = small_text(column, string);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    if (lv_obj_get_index(label) == 0) {
        lv_obj_add_flag(label, INTRODUCES);
    }
}

/* A rounded card that holds rows. */
lv_obj_t *ui_card(lv_obj_t *column)
{
    lv_obj_t *c = ui_box(column);
    lv_obj_set_size(c, COLUMN_WIDTH, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(c, CARD_RADIUS, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(CARD_COLOR), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_clip_corner(c, true, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *before = lv_obj_get_sibling(c, -1);
    if (!before || !lv_obj_has_flag(before, INTRODUCES)) {
        start_section(c);
    }
    return c;
}

/* A row: optional coloured icon, title, value on the right, optional chevron.
 * Rows after the first in a card get a divider line above them. */
lv_obj_t *ui_row(lv_obj_t *c, const char *icon, uint32_t icon_color,
                     const char *title, const char *value, bool chevron)
{
    lv_obj_t *r = ui_box(c);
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
        lv_obj_t *badge = ui_box(r);
        lv_obj_set_size(badge, ICON_SIZE, ICON_SIZE);
        lv_obj_set_style_radius(badge, 10, 0);
        lv_obj_set_style_bg_color(badge, lv_color_hex(icon_color), 0);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        lv_obj_t *glyph = ui_text(badge, icon, &solis_icons_24, ICON_COLOR);
        lv_obj_center(glyph);
    }

    lv_obj_t *t = ui_text(r, title, &lv_font_montserrat_16, TEXT_COLOR);
    lv_obj_set_flex_grow(t, 1);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);

    if (value) {
        lv_obj_t *v = ui_text(r, value, &lv_font_montserrat_16, SUBTLE_COLOR);
        lv_obj_set_style_max_width(v, 130, 0);
        lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
    }
    if (chevron) {
        ui_text(r, SOLIS_ICON_CARET_RIGHT, &solis_icons_16, SUBTLE_COLOR);
    }
    return r;
}

/* Lets a row's value take more room, for a short title and a long value. */
void ui_wide_value(lv_obj_t *r)
{
    lv_obj_set_style_max_width(lv_obj_get_child(r, -1), 190, 0);
}

/* A row for a value too long to sit beside its title (an IPv6 address): the
 * value goes under it, on as many lines as it needs. */
void ui_tall_row(lv_obj_t *c, const char *title, const char *value)
{
    lv_obj_t *r = ui_row(c, NULL, 0, title, NULL, false);
    lv_obj_set_height(r, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_ver(r, 14, 0);
    lv_obj_set_style_pad_row(r, 6, 0);
    lv_obj_set_flex_grow(lv_obj_get_child(r, 0), 0);
    lv_obj_t *v = ui_text(r, value, &lv_font_montserrat_16, SUBTLE_COLOR);
    lv_obj_set_width(v, LV_PCT(100));
    lv_label_set_long_mode(v, LV_LABEL_LONG_WRAP);
}

/* A slider across a card, between a small and a large icon. Its callback gets
 * VALUE_CHANGED while dragging and RELEASED at the end. */
lv_obj_t *ui_slider_row(lv_obj_t *c, const char *low, const char *high,
                            int min, int max, int value, lv_event_cb_t cb)
{
    lv_obj_t *r = ui_box(c);
    lv_obj_set_size(r, LV_PCT(100), ROW_HEIGHT);
    lv_obj_set_style_pad_hor(r, 16, 0);
    lv_obj_set_style_pad_column(r, 12, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ui_text(r, low, &solis_icons_16, SUBTLE_COLOR);
    lv_obj_t *slider = lv_slider_create(r);
    lv_obj_set_flex_grow(slider, 1);
    lv_obj_set_height(slider, 10);
    lv_slider_set_range(slider, min, max);
    lv_slider_set_value(slider, value, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, lv_color_hex(DIVIDER_COLOR),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(ACCENT_COLOR),
                              LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(ICON_COLOR), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 6, LV_PART_KNOB);
    lv_obj_add_event_cb(slider, cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(slider, cb, LV_EVENT_RELEASED, NULL);
    ui_text(r, high, &solis_icons_24, SUBTLE_COLOR);
    return slider;
}

lv_obj_t *ui_switch_row(lv_obj_t *c, const char *icon, uint32_t icon_color,
                        const char *title, bool on, lv_event_cb_t cb)
{
    lv_obj_t *r = ui_row(c, icon, icon_color, title, NULL, false);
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

bool ui_switched_on(lv_event_t *e)
{
    return lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
}

lv_obj_t *ui_bar(lv_obj_t *c, int percent, uint32_t color)
{
    lv_obj_t *holder = ui_box(c);
    lv_obj_set_size(holder, LV_PCT(100), 24);
    lv_obj_t *bar = lv_bar_create(holder);
    lv_obj_set_size(bar, COLUMN_WIDTH - 32, 8);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 1);
    lv_obj_set_style_bg_color(bar, lv_color_hex(DIVIDER_COLOR), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_bar_set_value(bar, percent, LV_ANIM_OFF);
    return bar;
}

/* A row that does something when tapped. */
lv_obj_t *ui_tap_row(lv_obj_t *r, lv_event_cb_t cb, void *data)
{
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r, cb, LV_EVENT_CLICKED, data);
    return r;
}

/* A row whose title is an action, in a colour: "Forget this network". */
void ui_action_row(lv_obj_t *c, const char *title, uint32_t color,
                       lv_event_cb_t cb)
{
    lv_obj_t *r = ui_tap_row(ui_row(c, NULL, 0, title, NULL, false), cb, NULL);
    lv_obj_set_style_text_color(lv_obj_get_child(r, 0), lv_color_hex(color), 0);
}

/* A list to choose one from, with a tick on the current one. */
void ui_option(lv_obj_t *c, const char *icon, uint32_t color,
                   const char *title, bool selected, lv_event_cb_t cb,
                   int value)
{
    lv_obj_t *r = ui_row(c, icon, color, title, NULL, false);
    if (selected) {
        ui_text(r, SOLIS_ICON_CHECK, &solis_icons_24, ACCENT_COLOR);
    }
    ui_tap_row(r, cb, (void *)(intptr_t)value);
}

int ui_picked(lv_event_t *e)
{
    return (int)(intptr_t)lv_event_get_user_data(e);
}

void ui_unavailable(lv_obj_t *column, const settings_page_t *page,
                    const char *why)
{
    lv_obj_t *r = ui_row(ui_card(column), page->icon, page->color, page->name,
                         "Unavailable", false);
    lv_obj_set_style_opa(r, LV_OPA_50, 0);
    ui_note(column, why);
}

lv_obj_t *ui_typing(lv_obj_t *root, const char *placeholder, uint32_t max,
                    lv_event_cb_t done, lv_event_cb_t cancel)
{
    lv_obj_t *field = lv_textarea_create(root);
    lv_obj_set_size(field, 290, 46);
    lv_obj_align(field, LV_ALIGN_TOP_MID, 0, UI_LIST_TOP);
    lv_textarea_set_one_line(field, true);
    lv_textarea_set_max_length(field, max);
    lv_textarea_set_placeholder_text(field, placeholder);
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
    lv_obj_t *keys = lv_keyboard_create(root);
    lv_obj_set_size(keys, 396, 200);
    lv_obj_align(keys, LV_ALIGN_TOP_MID, 0, UI_LIST_TOP + 56);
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
    lv_obj_set_style_bg_color(keys, lv_color_hex(KEY_COLOR),
                              LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(keys, lv_color_hex(TEXT_COLOR),
                                LV_PART_ITEMS | LV_STATE_CHECKED);
    /* The ✓ key is done; the keyboard key goes back. */
    lv_obj_add_event_cb(keys, done, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(field, done, LV_EVENT_READY,
                        NULL); /* the ↵ key tells the field */
    lv_obj_add_event_cb(keys, cancel, LV_EVENT_CANCEL, NULL);
    return field;
}

lv_obj_t *ui_typing_note(lv_obj_t *root, const char *string, uint32_t color)
{
    lv_obj_t *note = ui_text(root, string, &lv_font_montserrat_14, color);
    lv_obj_set_width(note, 270);
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(note, LV_ALIGN_TOP_MID, 0, UI_LIST_TOP + 264);
    return note;
}

/* ---- wheels ---- */

lv_obj_t *ui_wheel(lv_obj_t *parent, const char *options, int selected,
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

lv_obj_t *ui_number_wheel(lv_obj_t *parent, int first, int count, int digits,
                          int selected, int32_t width)
{
    char options[60 * 3 + 1];
    size_t n = 0;
    for (int i = 0; i < count; i++) {
        n += (size_t)snprintf(options + n, sizeof options - n, "%s%0*d",
                              i ? "\n" : "", digits, first + i);
    }
    return ui_wheel(parent, options, LV_CLAMP(0, selected - first, count - 1),
                    width);
}

lv_obj_t *ui_wheel_card(lv_obj_t *column)
{
    lv_obj_t *c = ui_card(column);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    return c;
}

void ui_time_wheels(lv_obj_t *c, ui_time_wheels_t *out, int minute)
{
    int hour = minute / 60;
    if (solis_settings_24_hour()) {
        out->hour = ui_number_wheel(c, 0, 24, 2, hour, 90);
        out->minute = ui_number_wheel(c, 0, 60, 2, minute % 60, 90);
        out->half = NULL;
    } else {
        out->hour = ui_wheel(c, "12\n1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11",
                             hour % 12, 90);
        out->minute = ui_number_wheel(c, 0, 60, 2, minute % 60, 90);
        out->half = ui_wheel(c, "AM\nPM", hour / 12, 90);
    }
}

int ui_picked_time(const ui_time_wheels_t *wheels)
{
    int hour = (int)lv_roller_get_selected(wheels->hour);
    if (wheels->half) { /* 12, 1, 2 ... 11 */
        hour += lv_roller_get_selected(wheels->half) ? 12 : 0;
    }
    return hour * 60 + (int)lv_roller_get_selected(wheels->minute);
}
