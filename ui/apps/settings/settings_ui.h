#pragma once

/* The blocks Settings pages are built from. A page's column holds captions,
 * cards and notes; a card holds rows; a row can hold a switch. */

#include <stdio.h>
#include <string.h>

#include "solis_app.h"
#include "solis_platform.h"
#include "solis_settings.h"
#include "solis_ui.h"

/* Brookesia's dark palette, as the launcher uses, and a light one after the
 * iPhone's. */
#define THEME(dark, light) (solis_settings_light() ? (light) : (dark))
#define BG_COLOR THEME(0x1A1A1A, 0xF2F2F7)
#define CARD_COLOR THEME(0x2C2C2E, 0xFFFFFF)
#define DIVIDER_COLOR THEME(0x3A3A3C, 0xE5E5EA)
#define KEY_COLOR THEME(0x48484A, 0xD1D1D6)
#define TEXT_COLOR THEME(0xFFFFFF, 0x000000)
#define SUBTLE_COLOR THEME(0x8E8E93, 0x6C6C70)
#define ACCENT_COLOR THEME(0x0A84FF, 0x007AFF)
#define DANGER_COLOR THEME(0xFF453A, 0xFF3B30)
#define GOOD_COLOR THEME(0x30D158, 0x34C759)
#define CHARGE_COLOR THEME(0x64D2FF, 0x32ADE6)
#define LOW_POWER_COLOR THEME(0xFFD60A, 0xFFCC00)
#define ICON_COLOR 0xFFFFFF /* on a coloured badge */

#define COLUMN_WIDTH 330
#define HEADER_Y 30
#define HEADER_HEIGHT 52
#define UI_LIST_TOP (HEADER_Y + HEADER_HEIGHT + 8)

/* A plain object: no style, no touch. */
lv_obj_t *ui_box(lv_obj_t *parent);
lv_obj_t *ui_text(lv_obj_t *parent, const char *string, const lv_font_t *font,
                  uint32_t color);

/* ---- in a column ---- */

/* A small heading over a card, or a paragraph under one. */
lv_obj_t *ui_caption(lv_obj_t *column, const char *string);
void ui_note(lv_obj_t *column, const char *string);
/* A rounded card that holds rows. */
lv_obj_t *ui_card(lv_obj_t *column);
/* A page for something this device lacks: a dimmed row, and why. */
void ui_unavailable(lv_obj_t *column, const settings_page_t *page,
                    const char *why);

/* ---- in a card ---- */

/* A row: optional coloured icon, title, value on the right, optional chevron. */
lv_obj_t *ui_row(lv_obj_t *card, const char *icon, uint32_t icon_color,
                 const char *title, const char *value, bool chevron);
/* Lets a row's value take more room, for a short title and a long value. */
void ui_wide_value(lv_obj_t *row);
/* For a value too long to sit beside its title: it goes under it. */
void ui_tall_row(lv_obj_t *card, const char *title, const char *value);
/* A slider between a small and a large icon. Its callback gets VALUE_CHANGED
 * while dragging and RELEASED at the end. */
lv_obj_t *ui_slider_row(lv_obj_t *card, const char *low, const char *high,
                        int min, int max, int value, lv_event_cb_t cb);
/* A row with a switch. */
lv_obj_t *ui_switch_row(lv_obj_t *card, const char *icon, uint32_t icon_color,
                        const char *title, bool on, lv_event_cb_t cb);
bool ui_switched_on(lv_event_t *e); /* in its callback */
/* A bar across the card under a row, 0 to 100. */
lv_obj_t *ui_bar(lv_obj_t *card, int percent, uint32_t color);
/* Makes a row do something when tapped. Returns the row. */
lv_obj_t *ui_tap_row(lv_obj_t *row, lv_event_cb_t cb, void *data);
/* A row whose title is an action, in a colour: "Forget this network". */
void ui_action_row(lv_obj_t *card, const char *title, uint32_t color,
                   lv_event_cb_t cb);
/* One of a list to choose from, with a tick if it's the current one. `cb` gets
 * `value` as its user data: ui_picked. */
void ui_option(lv_obj_t *card, const char *icon, uint32_t icon_color,
               const char *title, bool selected, lv_event_cb_t cb, int value);
int ui_picked(lv_event_t *e);

/* ---- typing, on a page that's `bare` ---- */

/* A line to type in, which it returns, and the keyboard: `done` when its tick is
 * tapped, `cancel` for the key that puts it away. */
lv_obj_t *ui_typing(lv_obj_t *root, const char *placeholder, uint32_t max,
                    lv_event_cb_t done, lv_event_cb_t cancel);
/* A few words under the keyboard: what to do, or what went wrong. */
lv_obj_t *ui_typing_note(lv_obj_t *root, const char *string, uint32_t color);

/* ---- wheels ---- */

/* A card that holds wheels side by side, and a wheel in it: its options are
 * separated by line breaks. */
lv_obj_t *ui_wheel_card(lv_obj_t *column);
lv_obj_t *ui_wheel(lv_obj_t *card, const char *options, int selected,
                   int32_t width);
/* One of numbers, each with at least `digits` digits. */
lv_obj_t *ui_number_wheel(lv_obj_t *card, int first, int count, int digits,
                          int selected, int32_t width);
/* The wheels for a time of day, in minutes since midnight: 24-hour, or with
 * AM and PM, as chosen in Date & Time. */
typedef struct {
    lv_obj_t *hour, *minute, *half; /* half: AM/PM, or NULL */
} ui_time_wheels_t;
void ui_time_wheels(lv_obj_t *card, ui_time_wheels_t *out, int minute);
int ui_picked_time(const ui_time_wheels_t *wheels);
