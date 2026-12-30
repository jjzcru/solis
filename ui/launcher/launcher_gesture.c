/* Edge gestures, as in Brookesia's Phone system: invisible areas along the bottom
 * and left edges on the top layer, so they work over every screen. Brookesia's
 * thresholds: 50 px of travel, and 800 ms to tell a quick swipe from a hold. */
#include "launcher_internal.h"
#include "solis_ui.h"

#define MIN_TRAVEL 50
#define HOLD_MS 800
#define BOTTOM_AREA_WIDTH 240
#define BOTTOM_AREA_HEIGHT 40
#define LEFT_AREA_WIDTH 28
#define LEFT_AREA_HEIGHT 240
#define BAR_HEIGHT 10
#define BAR_MAX_WIDTH (SOLIS_SCREEN_SIZE / 2)

static lv_obj_t *bottom_area;
static lv_obj_t *left_area;
static lv_obj_t *indicator;
static lv_point_t start;
static uint32_t start_ms;
static bool handled;

static void indicator_set_width(int32_t width)
{
    if (width <= 0) {
        lv_obj_add_flag(indicator, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_set_width(indicator, LV_MIN(width, BAR_MAX_WIDTH));
    lv_obj_remove_flag(indicator, LV_OBJ_FLAG_HIDDEN);
}

static void indicator_anim_width(void *obj, int32_t width)
{
    (void)obj;
    indicator_set_width(width);
}

/* The bar shrinks back with a bounce when released, like Brookesia's. */
static void indicator_release(void)
{
    if (lv_obj_has_flag(indicator, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, indicator);
    lv_anim_set_values(&a, lv_obj_get_width(indicator), 0);
    lv_anim_set_duration(&a, 300);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, indicator_anim_width);
    lv_anim_start(&a);
}

static void on_edge(lv_event_t *e)
{
    bool bottom = lv_event_get_current_target(e) != left_area;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    int32_t up = start.y - p.y;
    int32_t right = p.x - start.x;
    uint32_t held = lv_tick_elaps(start_ms);

    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        start = p;
        start_ms = lv_tick_get();
        handled = false;
        lv_anim_delete(indicator, indicator_anim_width);
        break;

    case LV_EVENT_PRESSING:
        if (handled || !bottom) {
            break;
        }
        indicator_set_width(up * 2);
        if (up >= MIN_TRAVEL && held >= HOLD_MS) {
            /* Swiped up and held: recents opens without waiting for the release. */
            handled = true;
            indicator_release();
            solis_launcher_recents();
        }
        break;

    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        indicator_release();
        if (handled) {
            break;
        }
        handled = true;
        if (bottom && up >= MIN_TRAVEL && held < HOLD_MS) {
            solis_launcher_home();
        } else if (!bottom && right >= MIN_TRAVEL && right > LV_ABS(up)) {
            solis_launcher_back();
        }
        break;

    default:
        break;
    }
}

static lv_obj_t *create_area(int32_t w, int32_t h, lv_align_t align)
{
    lv_obj_t *area = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(area);
    lv_obj_set_size(area, w, h);
    lv_obj_align(area, align, 0, 0);
    lv_obj_add_flag(area, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(area, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(area, on_edge, LV_EVENT_ALL, NULL);
    return area;
}

void launcher_gesture_create(void)
{
    bottom_area =
        create_area(BOTTOM_AREA_WIDTH, BOTTOM_AREA_HEIGHT, LV_ALIGN_BOTTOM_MID);
    left_area =
        create_area(LEFT_AREA_WIDTH, LEFT_AREA_HEIGHT, LV_ALIGN_LEFT_MID);

    /* White bar with a dark outline, so it shows over any app. */
    indicator = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(indicator);
    lv_obj_set_height(indicator, BAR_HEIGHT);
    lv_obj_set_style_radius(indicator, 5, 0);
    lv_obj_set_style_bg_color(indicator, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(indicator, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(indicator, lv_color_hex(LAUNCHER_BG_COLOR),
                                  0);
    lv_obj_set_style_border_width(indicator, 2, 0);
    lv_obj_align(indicator, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_remove_flag(indicator, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(indicator, LV_OBJ_FLAG_HIDDEN);
}

void launcher_gesture_set_back_enabled(bool enabled)
{
    if (enabled) {
        lv_obj_remove_flag(left_area, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(left_area, LV_OBJ_FLAG_HIDDEN);
    }
}

void launcher_gesture_delete(void)
{
    lv_obj_delete(bottom_area);
    lv_obj_delete(left_area);
    lv_obj_delete(indicator); /* also stops its animation */
    bottom_area = left_area = indicator = NULL;
}
