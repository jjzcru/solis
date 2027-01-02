#include "solis_battery_charging.h"

#include "lvgl.h"
#include "solis_chime.h"
#include "solis_icons.h"
#include "solis_platform.h"
#include "solis_screen.h"
#include "solis_settings.h"

#define RING_SIZE 300
#define RING_WIDTH 18
#define FILL_MS 1200
#define GOOD_COLOR 0x30D158

static lv_obj_t *overlay;
static lv_obj_t *ring;
static lv_timer_t *timer; /* to show it after the sound, then to close it */
static int level;         /* to show */

static void stop_timer(void)
{
    if (timer) {
        lv_timer_delete(timer);
        timer = NULL;
    }
}

static void fill_ring(void *arc, int32_t tenths);

void solis_battery_charging_close(void)
{
    stop_timer();
    if (!overlay) {
        return;
    }
    lv_obj_t *leaving = overlay;
    overlay = NULL;
    lv_anim_delete(ring, fill_ring);
    lv_obj_remove_flag(leaving, LV_OBJ_FLAG_CLICKABLE);
    if (solis_screen_is_on()) {
        lv_obj_fade_out(leaving, SOLIS_BATTERY_CHARGING_FADE_MS, 0);
        lv_obj_delete_delayed(leaving, SOLIS_BATTERY_CHARGING_FADE_MS);
    } else { /* the light has faded already */
        lv_obj_delete_async(leaving); /* we may be in one of its events */
    }
}

static void on_timer(lv_timer_t *t)
{
    (void)t;
    solis_battery_charging_close();
}

static void on_tap(lv_event_t *e)
{
    (void)e;
    solis_battery_charging_close();
}

/* In tenths of a percent: whole ones move in steps. */
static void fill_ring(void *arc, int32_t tenths)
{
    lv_arc_set_value(arc, tenths);
}

static lv_obj_t *add_text(const char *string, const lv_font_t *font,
                          uint32_t color, int32_t y)
{
    lv_obj_t *label = lv_label_create(overlay);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, string);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, y);
    return label;
}

void solis_battery_charging_show(int percent)
{
    solis_battery_charging_close();

    overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(overlay);
    lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(overlay, on_tap, LV_EVENT_CLICKED, NULL);

    ring = lv_arc_create(overlay);
    lv_obj_set_size(ring, RING_SIZE, RING_SIZE);
    lv_obj_center(ring);
    lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_style(ring, NULL, LV_PART_KNOB);
    lv_arc_set_rotation(ring, 270); /* from the top */
    lv_arc_set_bg_angles(ring, 0, 360);
    lv_arc_set_range(ring, 0, 1000);
    lv_obj_set_style_arc_width(ring, RING_WIDTH, LV_PART_MAIN);
    lv_obj_set_style_arc_color(ring, lv_color_hex(0x2C2C2E), LV_PART_MAIN);
    lv_obj_set_style_arc_width(ring, RING_WIDTH, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(ring, lv_color_hex(GOOD_COLOR),
                               LV_PART_INDICATOR);

    add_text(SOLIS_ICON_LIGHTNING_FILL, &solis_icons_48, GOOD_COLOR, -58);
    lv_obj_t *number = add_text("", &lv_font_montserrat_48, 0xFFFFFF, 6);
    lv_label_set_text_fmt(number, "%d%%", percent);
    add_text("Charging", &lv_font_montserrat_16, 0x8E8E93, 54);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ring);
    lv_anim_set_exec_cb(&a, fill_ring);
    lv_anim_set_values(&a, 0, percent * 10);
    lv_anim_set_duration(&a, FILL_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);

    if (solis_screen_is_on()) { /* else the light itself fades in */
        lv_obj_fade_in(overlay, SOLIS_BATTERY_CHARGING_FADE_MS, 0);
    }

    timer = lv_timer_create(on_timer, SOLIS_BATTERY_CHARGING_MS, NULL);
    /* Faded to black before it closes, so what's under it is never seen. */
    solis_screen_light_up(SOLIS_BATTERY_CHARGING_MS - SOLIS_SCREEN_FADE_OUT_MS -
                              300,
                          SOLIS_BATTERY_CHARGING_DIM);
}

static void on_sound_over(lv_timer_t *t)
{
    (void)t;
    solis_battery_charging_show(level);
}

void solis_battery_charging_begin(int percent)
{
    solis_battery_charging_close();
    bool quiet = solis_settings_dnd_now();
    if (quiet && !solis_screen_is_on()) {
        return; /* it mustn't light up, so there's nothing to show it on */
    }
    if (quiet || !solis_settings_charging_sound() ||
        !solis_platform_sound_available() || solis_settings_muted() ||
        solis_settings_volume() == 0) {
        solis_battery_charging_show(percent);
        return;
    }
    solis_platform_play(SOLIS_SOUND_CHARGING);
    level = percent;
    timer = lv_timer_create(on_sound_over, solis_chime_ms(SOLIS_SOUND_CHARGING),
                            NULL);
}

bool solis_battery_charging_visible(void)
{
    return overlay != NULL;
}
