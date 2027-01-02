/* Settings -> General -> About -> Name. */
#include "settings_page.h"
#include "settings_ui.h"
#include "solis_name.h"

static lv_obj_t *field;

static void on_done(lv_event_t *e)
{
    (void)e;
    solis_settings_set_name(lv_textarea_get_text(field));
    settings_show(&settings_about_page);
}

static void on_cancel(lv_event_t *e)
{
    (void)e;
    settings_show(&settings_about_page);
}

static void build(lv_obj_t *root)
{
    field = ui_typing(root, SOLIS_NAME_DEFAULT, SOLIS_NAME_MAX, on_done,
                      on_cancel);
    lv_textarea_set_text(field, solis_settings_name());
    ui_typing_note(root, "The setup network is called after it. Tap " LV_SYMBOL_OK
                         " when it's done.",
                   SUBTLE_COLOR);
}

const settings_page_t settings_name_page = {
    .name = "Name",
    .parent = &settings_about_page,
    .build = build,
    .bare = true,
    .starts_over = true, /* nothing half typed */
};
