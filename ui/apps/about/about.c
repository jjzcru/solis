/* What's running, and for how long. Also the smallest example of an app with
 * a timer, and so of a destroy that has work to do. */
#include "solis_app.h"
#include "solis_platform.h"

static lv_timer_t *timer;

static void show_uptime(lv_timer_t *t)
{
    lv_obj_t *label = lv_timer_get_user_data(t);
    uint32_t s = lv_tick_get() / 1000;
    lv_label_set_text_fmt(
        label, "Up %02lu:%02lu:%02lu", (unsigned long)(s / 3600),
        (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
}

static void create(lv_obj_t *screen)
{
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "Solis");
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -70);

    lv_obj_t *details = lv_label_create(screen);
    lv_label_set_text_fmt(details, "%s\nLVGL %d.%d.%d\n%d apps",
                          solis_platform_name(), LVGL_VERSION_MAJOR,
                          LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
                          (int)solis_app_count);
    lv_obj_set_style_text_align(details, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(details, lv_color_hex(0x9A9A9A), 0);
    lv_obj_align(details, LV_ALIGN_CENTER, 0, 10);

    lv_obj_t *uptime = lv_label_create(screen);
    lv_obj_align(uptime, LV_ALIGN_CENTER, 0, 110);
    timer = lv_timer_create(show_uptime, 1000, uptime);
    show_uptime(timer);
}

static void destroy(void)
{
    /* The timer points at a label that's about to be deleted. */
    lv_timer_delete(timer);
    timer = NULL;
}

const solis_app_t about_app = {
    .id = "about",
    .name = "About",
    .icon = SOLIS_ICON_INFO,
    .color = 0x5E5CE6,
    .create = create,
    .destroy = destroy,
};
