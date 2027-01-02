#pragma once

/* Settings is made of pages. A page is one settings_page_t, which says what it's
 * called, where it's reached from and how to build it; settings_app.c shows it
 * (the header, the back button, scrolling, redrawing) and a menu is a list of
 * pages. To add one:
 *   1. Define it in a page_*.c, from the blocks in settings_ui.h.
 *   2. Declare it below.
 *   3. Put it in its parent's list (page_home.c, page_general.c). */

#include "lvgl.h"

typedef struct settings_page {
    const char *name;  /* on its row in a menu */
    const char *title; /* on its header, if that's different */
    const char *icon;  /* on its row, with its colour; may be NULL */
    uint32_t color;
    const struct settings_page *parent; /* where back goes; NULL: out */

    /* Adds the page's content to a scrolling column. With `bare`, to the page
     * itself, under the header (UI_LIST_TOP). */
    void (*build)(lv_obj_t *column);
    bool bare;

    /* All optional. */
    /* What its row shows on the right, in `out` or a constant. */
    const char *(*value)(char *out, size_t size);
    /* What the page shows, as text: when it changes, the page is built again,
     * at the same place in the list. */
    void (*describe)(char *out, size_t size);
    void (*update)(void); /* often while it's shown, for what moves */
    void (*opened)(void); /* from its row */
    void (*left)(void);   /* for another page, or another app */
    bool starts_over;     /* coming back to the app shows its parent */
} settings_page_t;

/* Shows a page; the one shown is built again. */
void settings_show(const settings_page_t *page);

/* Rows that open pages, in a card, each with its value. */
void settings_rows(lv_obj_t *card, const settings_page_t *const *pages,
                   size_t count);
/* Their values, for the `describe` of a page that shows them. */
void settings_describe_rows(const settings_page_t *const *pages, size_t count,
                            char *out, size_t size);
#define SETTINGS_COUNT(pages) (sizeof(pages) / sizeof(pages)[0])

/* Opens a page to choose a time of day, in minutes since midnight. `picked` is
 * called if one is set; either way it goes back to `back`. */
void settings_pick_time(const char *name, int minute,
                        const settings_page_t *back,
                        void (*picked)(int minute));

/* Used by more than one page. */
const char *settings_wifi_summary(char *out, size_t size);
const char *settings_battery_text(char *out, size_t size);

/* page_home.c */
extern const settings_page_t settings_home_page;
/* page_wifi.c, page_wifi_setup.c */
extern const settings_page_t settings_wifi_page, settings_wifi_saved_page,
    settings_wifi_network_page, settings_wifi_join_page,
    settings_wifi_phone_page;
/* Opens the page that asks for a network's password. */
void settings_wifi_ask_password(const char *ssid);
/* page_battery.c */
extern const settings_page_t settings_battery_page, settings_auto_lock_page;
/* page_display.c */
extern const settings_page_t settings_display_page, settings_appearance_page,
    settings_action_page;
/* page_sound.c */
extern const settings_page_t settings_sound_page;
/* page_dnd.c */
extern const settings_page_t settings_dnd_page;
/* page_general.c */
extern const settings_page_t settings_general_page, settings_about_page,
    settings_storage_page, settings_language_page, settings_bluetooth_page;
/* page_name.c */
extern const settings_page_t settings_name_page;
/* page_update.c */
extern const settings_page_t settings_update_page;
/* page_reset.c */
extern const settings_page_t settings_reset_page;
/* page_date_time.c */
extern const settings_page_t settings_date_time_page, settings_set_time_page,
    settings_time_zone_page, settings_cities_page;
