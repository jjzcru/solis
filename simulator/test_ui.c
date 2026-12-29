/* Drives the UI through a fake touchscreen, without opening a window. */
#include <stdio.h>
#include <string.h>

#include "solis_ui.h"

static uint8_t pixels[SOLIS_SCREEN_SIZE * 40 * 2];
static uint32_t now_ms;
static lv_indev_state_t touch_state = LV_INDEV_STATE_RELEASED;
static lv_point_t touch_point;

static uint32_t tick(void) { return now_ms; }

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *data)
{
    (void)area;
    (void)data;
    lv_display_flush_ready(display);
}

static void read_touch(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->point = touch_point;
    data->state = touch_state;
}

static void run_ms(uint32_t ms)
{
    for (uint32_t i = 0; i < ms; i += 5) {
        now_ms += 5;
        lv_timer_handler();
    }
}

static void tap(int32_t x, int32_t y)
{
    touch_point = (lv_point_t){x, y};
    touch_state = LV_INDEV_STATE_PRESSED;
    run_ms(100);
    touch_state = LV_INDEV_STATE_RELEASED;
    run_ms(100);
}

static int has_label(lv_obj_t *parent, const char *text)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
        if (lv_obj_check_type(child, &lv_label_class) && strcmp(lv_label_get_text(child), text) == 0) {
            return 1;
        }
        if (has_label(child, text)) {
            return 1;
        }
    }
    return 0;
}

#define CHECK(condition)                                              \
    do {                                                              \
        if (!(condition)) {                                           \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);   \
            return 1;                                                 \
        }                                                             \
    } while (0)

int main(void)
{
    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t *display = lv_display_create(SOLIS_SCREEN_SIZE, SOLIS_SCREEN_SIZE);
    lv_display_set_flush_cb(display, flush);
    lv_display_set_buffers(display, pixels, NULL, sizeof(pixels), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_indev_t *touch = lv_indev_create();
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touch, read_touch);

    solis_ui_init();
    run_ms(100);

    const int32_t center = SOLIS_SCREEN_SIZE / 2;
    CHECK(has_label(lv_screen_active(), "Tap me"));
    tap(center, 30); /* above the button */
    CHECK(has_label(lv_screen_active(), "Tap me"));
    tap(center, center);
    CHECK(has_label(lv_screen_active(), "Taps: 1"));
    tap(center, center);
    CHECK(has_label(lv_screen_active(), "Taps: 2"));

    puts("ok");
    return 0;
}
