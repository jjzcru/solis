/* Choosing a time of day, for any page that needs one (settings_pick_time). */
#include "settings_page.h"
#include "settings_ui.h"

static ui_time_wheels_t wheels;
static int start; /* where the wheels open */
static void (*chosen)(int minute);

static void build(lv_obj_t *column);

/* Not const: what it's called and where back goes depend on who asks. */
static settings_page_t page = {.build = build, .starts_over = true};

static void on_set(lv_event_t *e)
{
    (void)e;
    chosen(ui_picked_time(&wheels));
    settings_show(page.parent);
}

static void build(lv_obj_t *column)
{
    ui_time_wheels(ui_wheel_card(column), &wheels, start);
    ui_action_row(ui_card(column), "Set", ACCENT_COLOR, on_set);
}

void settings_pick_time(const char *name, int minute,
                        const settings_page_t *back,
                        void (*picked)(int minute))
{
    page.name = name;
    page.parent = back;
    start = minute;
    chosen = picked;
    settings_show(&page);
}
