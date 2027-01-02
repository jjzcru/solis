/* Drives the UI through a fake touchscreen, without opening a window. */
#include <stdio.h>
#include <string.h>

#include <stdlib.h>
#include <time.h>

#include "sim_platform.h"
#include "solis_name.h"
#include "solis_battery.h"
#include "solis_chime.h"
#include "solis_launcher.h"
#include "solis_screen.h"
#include "solis_battery_alert.h"
#include "solis_battery_charging.h"
#include "solis_power_off.h"
#include "solis_settings.h"
#include "solis_store.h"
#include "solis_ui.h"
#include "solis_updates.h"
#include "src/display/lv_display_private.h"

extern const solis_app_t counter_app;
extern const solis_app_t about_app;
extern const solis_app_t face_app;
extern const solis_app_t settings_app;

static uint8_t pixels[SOLIS_SCREEN_SIZE * 40 * 2];
static uint32_t now_ms;
static lv_indev_state_t touch_state = LV_INDEV_STATE_RELEASED;
static lv_point_t touch_point;

static uint32_t tick(void)
{
    return now_ms;
}

static uint32_t flushes; /* how many times something was drawn to the display */

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *data)
{
    flushes++;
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

static lv_obj_t *find_label(lv_obj_t *parent, const char *text)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
        if (lv_obj_check_type(child, &lv_label_class) &&
            strcmp(lv_label_get_text(child), text) == 0) {
            return child;
        }
        lv_obj_t *found = find_label(child, text);
        if (found) {
            return found;
        }
    }
    return NULL;
}

static int has_label(lv_obj_t *parent, const char *text)
{
    return find_label(parent, text) != NULL;
}

/* Whether a label showing `text` can be seen: has_label finds hidden ones too. */
static int shows(const char *text)
{
    lv_obj_t *label = find_label(lv_screen_active(), text);
    return label && lv_obj_is_visible(label);
}

/* The status bar's clock: the label reading like "12:34" or "--:--". */
static lv_obj_t *find_clock(lv_obj_t *parent)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
        if (lv_obj_check_type(child, &lv_label_class)) {
            const char *text = lv_label_get_text(child);
            if (strlen(text) == 5 && text[2] == ':') {
                return child;
            }
        }
        lv_obj_t *found = find_clock(child);
        if (found) {
            return found;
        }
    }
    return NULL;
}

/* The width of home's battery, whose number (maybe hidden) is `number`. */
static int32_t battery_width(const char *number)
{
    lv_obj_t *label = find_label(lv_screen_active(), number);
    return label ? lv_obj_get_width(lv_obj_get_parent(lv_obj_get_parent(label)))
                 : 0;
}

/* Whether the clock is in the middle of the screen, give or take a pixel. */
static int clock_centred(void)
{
    lv_obj_t *clock = find_clock(lv_screen_active());
    if (!clock) {
        return 0;
    }
    lv_area_t a;
    lv_obj_get_coords(clock, &a);
    return LV_ABS(a.x1 + a.x2 + 1 - SOLIS_SCREEN_SIZE) <= 2;
}

/* Taps the middle of the label showing `text`, like a finger would. */
static int tap_text(const char *text)
{
    lv_obj_t *label = find_label(lv_screen_active(), text);
    if (!label) {
        return 0;
    }
    lv_obj_scroll_to_view_recursive(label, LV_ANIM_OFF);
    run_ms(50); /* let the scroll snap settle */
    lv_area_t a;
    lv_obj_get_coords(label, &a);
    tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2);
    return 1;
}

/* Drags from `from` by (dx, dy) in 10 px steps, then holds still for `hold_ms`. */
static void drag(lv_point_t from, int32_t dx, int32_t dy, uint32_t hold_ms)
{
    touch_point = from;
    touch_state = LV_INDEV_STATE_PRESSED;
    run_ms(30);
    int32_t steps = LV_MAX(LV_ABS(dx), LV_ABS(dy)) / 10;
    for (int32_t i = 1; i <= steps; i++) {
        touch_point.x = from.x + dx * i / steps;
        touch_point.y = from.y + dy * i / steps;
        run_ms(10);
    }
    run_ms(hold_ms);
    touch_state = LV_INDEV_STATE_RELEASED;
    run_ms(50);
}

static const lv_point_t bottom_edge = {SOLIS_SCREEN_SIZE / 2,
                                       SOLIS_SCREEN_SIZE - 15};
static const lv_point_t left_edge = {10, SOLIS_SCREEN_SIZE / 2};

static void swipe_home(void)
{
    drag(bottom_edge, 0, -120, 0);
}
static void swipe_recents(void)
{
    drag(bottom_edge, 0, -120, 900);
}
static void swipe_back(void)
{
    drag(left_edge, 150, 0, 0);
}

/* Drags the recents card titled `name` upwards. */
static int swipe_card_up(const char *name)
{
    lv_obj_t *label = find_label(lv_screen_active(), name);
    if (!label) {
        return 0;
    }
    lv_area_t a;
    lv_obj_get_coords(label, &a);
    drag((lv_point_t){(a.x1 + a.x2) / 2, a.y2 + 80}, 0, -120, 0);
    return 1;
}

/* The first object of `cls` under `parent`, depth first. */
static lv_obj_t *find_class(lv_obj_t *parent, const lv_obj_class_t *cls)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
        if (lv_obj_check_type(child, cls)) {
            return child;
        }
        lv_obj_t *found = find_class(child, cls);
        if (found) {
            return found;
        }
    }
    return NULL;
}

/* Taps the middle of an object. */
static void tap_obj(lv_obj_t *obj)
{
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2);
}

/* Taps the `nth` label (from 0) showing `text`: a caption and a row can share
 * one. */
static int nth_label(lv_obj_t *parent, const char *text, int *nth,
                     lv_obj_t **out)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
        if (lv_obj_check_type(child, &lv_label_class) &&
            strcmp(lv_label_get_text(child), text) == 0 && (*nth)-- == 0) {
            *out = child;
            return 1;
        }
        if (nth_label(child, text, nth, out)) {
            return 1;
        }
    }
    return 0;
}

static int tap_obj_named(const char *text, int nth)
{
    lv_obj_t *label;
    if (!nth_label(lv_screen_active(), text, &nth, &label)) {
        return 0;
    }
    lv_obj_scroll_to_view_recursive(label, LV_ANIM_OFF);
    run_ms(50);
    tap_obj(label);
    return 1;
}

/* Turns the switch beside the `nth` label showing `text`. */
static int flip_switch(const char *text, int nth)
{
    lv_obj_t *label;
    if (!nth_label(lv_screen_active(), text, &nth, &label)) {
        return 0;
    }
    lv_obj_t *toggle = find_class(lv_obj_get_parent(label), &lv_switch_class);
    if (!toggle) {
        return 0;
    }
    lv_obj_scroll_to_view_recursive(toggle, LV_ANIM_OFF);
    run_ms(50);
    tap_obj(toggle);
    run_ms(1000); /* and the page redraws */
    return 1;
}

/* Types a password on the join page and presses the keyboard's check key. */
static int enter_password(const char *password)
{
    lv_obj_t *field = find_class(lv_screen_active(), &lv_textarea_class);
    lv_obj_t *keys = find_class(lv_screen_active(), &lv_keyboard_class);
    if (!field || !keys) {
        return 0;
    }
    lv_textarea_set_text(field, password);
    lv_obj_send_event(keys, LV_EVENT_READY, NULL);
    return 1;
}

/* The last network used; false if none is saved. */
static int saved_network(char *ssid, size_t size)
{
    snprintf(ssid, size, "%s", solis_settings_wifi_saved(0));
    return ssid[0] != '\0';
}

static int connected_to(const char *name)
{
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    return solis_platform_wifi_state(ssid, sizeof ssid) ==
               SOLIS_WIFI_CONNECTED &&
           strcmp(ssid, name) == 0;
}

/* Lets a screen transition finish. */
static void settle(void)
{
    run_ms(400);
}

static uint32_t screen_count(void)
{
    return lv_display_get_default()->screen_cnt;
}

static uint32_t timer_count(void)
{
    uint32_t n = 0;
    for (lv_timer_t *t = lv_timer_get_next(NULL); t; t = lv_timer_get_next(t)) {
        n++;
    }
    return n;
}

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);            \
            return 1;                                                          \
        }                                                                      \
    } while (0)

static char ssid_now[SOLIS_WIFI_SSID_MAX + 1];

int main(void)
{
    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t *display =
        lv_display_create(SOLIS_SCREEN_SIZE, SOLIS_SCREEN_SIZE);
    lv_display_set_flush_cb(display, flush);
    lv_display_set_buffers(display, pixels, NULL, sizeof(pixels),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_indev_t *touch = lv_indev_create();
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touch, read_touch);

    solis_ui_init();
    settle();
    /* The screen turns off after 30 s without a touch by default. Most of these
     * tests wait longer than that in simulated time, so it's off ("Never")
     * except in the tests of the screen itself. */
    CHECK(solis_settings_screen_timeout() ==
          SOLIS_SETTINGS_DEFAULT_SCREEN_TIMEOUT);
    solis_settings_set_screen_timeout(0);
    const uint32_t screens_at_home = screen_count();
    const uint32_t timers_at_home = timer_count();

    /* Home lists every app. */
    CHECK(solis_launcher_current() == NULL);
    CHECK(has_label(lv_screen_active(), "Counter"));
    CHECK(has_label(lv_screen_active(), "About"));

    /* Tapping an icon opens the app. Counter is found by its count, not its button
     * text, so the buttons can be renamed freely. */
    CHECK(tap_text("Counter"));
    settle();
    CHECK(solis_launcher_current() == &counter_app);
    CHECK(has_label(lv_screen_active(), "Taps: 0"));

    const int32_t center = SOLIS_SCREEN_SIZE / 2;
    tap(center, center + 180); /* below both buttons */
    CHECK(has_label(lv_screen_active(), "Taps: 0"));
    tap(center, center);
    tap(center, center);
    CHECK(has_label(lv_screen_active(), "Taps: 2"));
    tap(center, center + 115); /* the reset button, below the main one */
    CHECK(has_label(lv_screen_active(), "Taps: 0"));
    tap(center, center);
    tap(center, center);
    CHECK(has_label(lv_screen_active(), "Taps: 2"));
    lv_obj_t *counter_screen = lv_screen_active();

    /* A quick swipe up from the bottom edge goes home; the app keeps running. */
    swipe_home();
    settle();
    CHECK(solis_launcher_current() == NULL);
    CHECK(has_label(lv_screen_active(), "About"));
    CHECK(solis_launcher_is_running(&counter_app));

    /* Opening it again brings back the same screen, state and all. */
    CHECK(tap_text("Counter"));
    settle();
    CHECK(lv_screen_active() == counter_screen);
    CHECK(has_label(lv_screen_active(), "Taps: 2"));

    /* Swiping right from the left edge is back, which goes home. */
    swipe_back();
    settle();
    CHECK(solis_launcher_current() == NULL);

    /* A swipe up that isn't from the bottom edge does nothing. */
    CHECK(tap_text("About"));
    settle();
    drag((lv_point_t){center, center}, 0, -120, 0);
    settle();
    CHECK(solis_launcher_current() == &about_app);

    /* Swipe up and hold: recents, with a card per running app, most recent first. */
    swipe_recents();
    settle();
    CHECK(solis_launcher_recents_visible());
    CHECK(solis_launcher_current() == NULL);
    CHECK(has_label(lv_screen_active(), "About"));
    CHECK(has_label(lv_screen_active(), "Counter"));

    /* Tapping a card opens that app. */
    CHECK(tap_text("Counter"));
    settle();
    CHECK(solis_launcher_current() == &counter_app);
    CHECK(!solis_launcher_recents_visible());

    /* Swiping a card up closes its app; recents stays while apps remain. */
    swipe_recents();
    settle();
    CHECK(swipe_card_up("About"));
    settle();
    CHECK(!solis_launcher_is_running(&about_app));
    CHECK(solis_launcher_is_running(&counter_app));
    CHECK(solis_launcher_recents_visible());
    CHECK(!has_label(lv_screen_active(), "About"));

    /* Closing the last app leaves recents for home. */
    CHECK(swipe_card_up("Counter"));
    settle();
    CHECK(!solis_launcher_is_running(&counter_app));
    CHECK(!solis_launcher_recents_visible());
    CHECK(has_label(lv_screen_active(), "About")); /* the home icon */

    /* With nothing running, recents doesn't open. */
    swipe_recents();
    settle();
    CHECK(!solis_launcher_recents_visible());

    /* The trash button closes everything. */
    CHECK(tap_text("Counter"));
    settle();
    swipe_home();
    settle();
    CHECK(tap_text("About"));
    settle();
    swipe_recents();
    settle();
    tap(center, SOLIS_SCREEN_SIZE - 48 - 28);
    settle();
    CHECK(!solis_launcher_is_running(&counter_app));
    CHECK(!solis_launcher_is_running(&about_app));
    CHECK(!solis_launcher_recents_visible());

    /* Opening, backgrounding and closing every app leaks no screens or timers. */
    for (size_t i = 0; i < 10 * solis_app_count; i++) {
        const solis_app_t *app = solis_apps[i % solis_app_count];
        CHECK(tap_text(app->name));
        settle();
        CHECK(solis_launcher_current() == app);
        swipe_home();
        settle();
        solis_launcher_close(app);
    }
    CHECK(screen_count() == screens_at_home);
    CHECK(timer_count() == timers_at_home);

    /* Closing the app on screen goes home. */
    solis_launcher_open(&about_app);
    settle();
    solis_launcher_close(&about_app);
    settle();
    CHECK(solis_launcher_current() == NULL);
    CHECK(screen_count() == screens_at_home);

    /* Opening during a transition is ignored rather than stacking screens. */
    solis_launcher_open(&about_app);
    solis_launcher_open(&counter_app);
    settle();
    CHECK(solis_launcher_current() == &about_app);
    solis_launcher_close_all();
    settle();
    CHECK(screen_count() == screens_at_home);

    /* The BOOT button: Counter counts clicks and resets on a long press... */
    CHECK(tap_text("Counter"));
    settle();
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_LONG);
    CHECK(has_label(lv_screen_active(), "Taps: 0"));
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_CLICK);
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_CLICK);
    CHECK(has_label(lv_screen_active(), "Taps: 2"));
    CHECK(solis_launcher_current() == &counter_app);
    /* ...and leaves the double click to the launcher, which opens recents. */
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_DOUBLE);
    settle();
    CHECK(solis_launcher_recents_visible());
    /* Where nothing handles it, a click goes home: from recents, and from an app
     * without a button hook. */
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_CLICK);
    settle();
    CHECK(!solis_launcher_recents_visible() &&
          solis_launcher_current() == NULL);
    solis_launcher_open(&about_app);
    settle();
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_CLICK);
    settle();
    CHECK(solis_launcher_current() == NULL);
    solis_launcher_close_all();
    settle();

    /* A PWR click turns the screen off, like a phone's side button: the light
     * goes off, drawing stops, and the app keeps its place. */
    solis_launcher_open(&about_app);
    settle();
    uint32_t layer_children = lv_obj_get_child_count(lv_layer_sys());
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    /* It fades out first, and counts as off meanwhile. */
    const int full = sim_brightness();
    CHECK(!solis_screen_is_on() && sim_screen_on());
    run_ms(SOLIS_SCREEN_FADE_OUT_MS / 2);
    /* Halfway to the eye is well under half the light. */
    CHECK(sim_brightness() < full / 2 && sim_brightness() > 1 &&
          sim_screen_on());
    run_ms(SOLIS_SCREEN_FADE_OUT_MS);
    CHECK(!solis_screen_is_on() && !sim_screen_on());
    CHECK(!lv_display_is_invalidation_enabled(NULL));
    CHECK(solis_launcher_current() == &about_app);
    /* While it's off, a BOOT press only wakes it: a click doesn't go home. */
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_CLICK);
    CHECK(solis_screen_is_on() && sim_screen_on());
    CHECK(lv_display_is_invalidation_enabled(NULL));
    settle();
    CHECK(solis_launcher_current() == &about_app);
    CHECK(lv_obj_get_child_count(lv_layer_sys()) ==
          layer_children); /* nothing left behind */
    /* A PWR click turns it off and the next one on again. */
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    CHECK(!solis_screen_is_on());
    run_ms(SOLIS_SCREEN_FADE_OUT_MS / 2); /* in the middle of the fade */
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    CHECK(solis_screen_is_on());
    settle();
    CHECK(sim_screen_on() && sim_brightness() == full);
    CHECK(lv_display_is_invalidation_enabled(NULL));
    CHECK(solis_launcher_current() == &about_app);
    solis_launcher_close_all();
    settle();
    /* PWR never reaches apps: in Counter, its long press doesn't reset the count
     * (BOOT's would) and its double click doesn't open recents. */
    CHECK(tap_text("Counter"));
    settle();
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_CLICK);
    CHECK(!has_label(lv_screen_active(), "Taps: 0"));
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_LONG);
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_DOUBLE);
    settle();
    CHECK(!has_label(lv_screen_active(), "Taps: 0"));
    CHECK(solis_launcher_current() == &counter_app &&
          !solis_launcher_recents_visible());
    CHECK(solis_screen_is_on());
    solis_launcher_close_all();
    settle();

    /* While it's off nothing is drawn, even with an app animating (Face's eyes
     * move all the time); on again, the whole screen is redrawn. */
    solis_launcher_open(&face_app);
    settle();
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    run_ms(SOLIS_SCREEN_FADE_OUT_MS + 100);
    uint32_t flushes_off = flushes;
    run_ms(2000);
    CHECK(flushes == flushes_off);
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    run_ms(100);
    CHECK(flushes > flushes_off);
    solis_launcher_close_all();
    settle();

    /* A tap wakes it too, and only wakes it: the tap doesn't open the app under it. */
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    CHECK(!solis_screen_is_on());
    CHECK(tap_text("Counter"));
    settle();
    CHECK(solis_screen_is_on() && sim_screen_on());
    CHECK(solis_launcher_current() == NULL);
    CHECK(lv_obj_get_child_count(lv_layer_sys()) == layer_children);
    CHECK(tap_text("Counter")); /* now it does */
    settle();
    CHECK(solis_launcher_current() == &counter_app);
    solis_launcher_close_all();
    settle();

    /* The timeout: chosen in Battery (Auto-lock), saved, and the screen turns off after that
     * long without a touch or a press... */
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Battery"));
    settle();
    CHECK(has_label(lv_screen_active(), "Never")); /* as the tests set it */
    CHECK(tap_text("Auto-lock"));
    settle();
    CHECK(tap_text("15 seconds"));
    settle();
    int32_t timeout_saved = 0;
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "timeout", &timeout_saved) &&
          timeout_saved == 15);
    run_ms(14000);
    CHECK(solis_screen_is_on());
    run_ms(1500);
    CHECK(!solis_screen_is_on());
    /* ...counting from the last use: a button press starts the wait again... */
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK); /* wakes */
    run_ms(10000);
    solis_ui_button(SOLIS_BUTTON_BOOT,
                    SOLIS_PRESS_DOUBLE); /* recents, and counts as use */
    run_ms(10000);
    CHECK(solis_screen_is_on());
    run_ms(6000);
    CHECK(!solis_screen_is_on());
    /* ...and "Never" keeps it on. */
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    solis_settings_set_screen_timeout(0);
    run_ms(10 * 60 * 1000);
    CHECK(solis_screen_is_on());
    solis_ui_button(SOLIS_BUTTON_BOOT,
                    SOLIS_PRESS_CLICK); /* out of recents, home */
    settle();
    solis_launcher_close_all();
    settle();

    /* Raise to wake: on by default, with a switch under Display & brightness. */
    CHECK(solis_settings_raise_to_wake());
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Display & Brightness"));
    settle();
    CHECK(has_label(lv_screen_active(), "Raise to wake"));
    solis_launcher_close_all();
    settle();
    /* A watch lying flat (as the simulator's is) never wakes by itself... */
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    run_ms(60000);
    CHECK(!solis_screen_is_on());
    /* ...nor with the arm hanging, the screen sideways; raising it to look does. */
    const solis_motion_t hanging = {.ay = -1.0f},
                         halfway = {.ay = -0.85f, .az = 0.5f},
                         looking = {.ay = -0.3f, .az = 0.95f};
    sim_motion_override(&hanging);
    run_ms(1000);
    CHECK(!solis_screen_is_on());
    sim_motion_override(&looking);
    run_ms(400);
    CHECK(solis_screen_is_on() && sim_screen_on());
    /* A slow drift up, over more than 1.5 s, isn't a raise. */
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    sim_motion_override(&hanging);
    run_ms(500);
    sim_motion_override(&halfway);
    run_ms(2000);
    sim_motion_override(&looking);
    run_ms(1000);
    CHECK(!solis_screen_is_on());
    /* Turned off (and saved), raising does nothing. */
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    solis_settings_set_raise_to_wake(false);
    int32_t raise_saved = 1;
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "raise", &raise_saved) &&
          raise_saved == 0);
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    sim_motion_override(&hanging);
    run_ms(500);
    sim_motion_override(&looking);
    run_ms(1000);
    CHECK(!solis_screen_is_on());
    solis_settings_set_raise_to_wake(true);
    sim_motion_override(NULL);
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    CHECK(solis_screen_is_on());

    /* Tap to wake: on by default, with a switch next to raise to wake... */
    CHECK(solis_settings_tap_to_wake());
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Display & Brightness"));
    settle();
    CHECK(has_label(lv_screen_active(), "Tap to wake"));
    solis_launcher_close_all();
    settle();
    /* ...and off (saved), a touch on the dark screen does nothing: it neither
     * wakes it nor opens the app under it. */
    solis_settings_set_tap_to_wake(false);
    int32_t tap_saved = 1;
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "tap", &tap_saved) &&
          tap_saved == 0);
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    CHECK(tap_text("Counter"));
    settle();
    run_ms(SOLIS_SCREEN_FADE_OUT_MS + 100);
    CHECK(!solis_screen_is_on() && !sim_screen_on());
    CHECK(solis_launcher_current() == NULL);
    /* The buttons still wake it. */
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_CLICK);
    CHECK(solis_screen_is_on());
    CHECK(solis_launcher_current() == NULL);
    solis_settings_set_tap_to_wake(true);

    /* Counter keeps its count in the store: it loads it when it opens... */
    CHECK(solis_store_set_i32("counter", "taps", 41));
    CHECK(tap_text("Counter"));
    settle();
    CHECK(has_label(lv_screen_active(), "Taps: 41"));
    tap(center, center);
    CHECK(has_label(lv_screen_active(), "Taps: 42"));
    /* ...saves it when it goes to the background... */
    swipe_home();
    settle();
    int32_t saved = 0;
    CHECK(solis_store_get_i32("counter", "taps", &saved) && saved == 42);
    /* ...so another app can read it: Face starts sad on an even count... */
    CHECK(tap_text("Face"));
    settle();
    CHECK(has_label(lv_screen_active(), "Sad"));
    /* ...and a tap moves it on to the next mood, sad to happy. */
    tap(center, center);
    CHECK(has_label(lv_screen_active(), "Happy"));
    /* When Counter's count changes, Face starts again from it when it comes back:
     * odd starts happy. */
    solis_launcher_open(&counter_app);
    settle();
    tap(center, center);
    solis_launcher_close(&counter_app); /* closing saves too */
    settle();
    CHECK(solis_store_get_i32("counter", "taps", &saved) && saved == 43);
    solis_launcher_open(&face_app);
    settle();
    CHECK(has_label(lv_screen_active(), "Happy"));
    tap(center, center);
    CHECK(has_label(lv_screen_active(), "Neutral"));
    solis_launcher_close_all();
    settle();

    /* Settings: the list shows each section with its current value... */
    CHECK(tap_text("Settings"));
    settle();
    CHECK(solis_launcher_current() == &settings_app);
    CHECK(has_label(lv_screen_active(), "Display & Brightness"));
    CHECK(has_label(lv_screen_active(), "70%")); /* the default brightness */
    /* ...a section opens as a page, and back returns to the list, inside the app. */
    CHECK(tap_text("Display & Brightness"));
    settle();
    CHECK(has_label(lv_screen_active(), "Screen brightness"));
    swipe_back();
    settle();
    CHECK(solis_launcher_current() == &settings_app);
    CHECK(has_label(lv_screen_active(), "General"));
    CHECK(!has_label(lv_screen_active(), "Screen brightness"));
    /* Pages scroll wherever the drag starts, including on rows that are only
     * text (About's), not just on rows you can tap. */
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("About"));
    settle();
    lv_obj_t *device_list =
        lv_obj_get_parent(find_label(lv_screen_active(), "System"));
    CHECK(lv_obj_get_scroll_y(device_list) == 0);
    drag((lv_point_t){center, 330}, 0, -150, 0);
    settle();
    CHECK(lv_obj_get_scroll_y(device_list) > 100);
    /* The release's version, from solis.json, and the network: Wi-Fi is off. */
    CHECK(has_label(lv_screen_active(), SOLIS_VERSION));
    CHECK(has_label(lv_screen_active(), "Network"));
    CHECK(has_label(lv_screen_active(), "02:53:4F:4C:49:53"));
    CHECK(has_label(lv_screen_active(), "Off"));
    CHECK(has_label(lv_screen_active(), "None"));
    swipe_back();
    settle();

    /* Choosing a time zone applies it, saves it, and the list shows it. */
    CHECK(tap_text("Date & Time"));
    settle();
    CHECK(has_label(lv_screen_active(), "UTC"));
    CHECK(tap_obj_named("Time zone", 1));
    settle();
    CHECK(tap_text("Japan"));
    settle();
    char tz[32] = "";
    CHECK(solis_store_get_str(SOLIS_SETTINGS_NS, "tz", tz, sizeof tz) &&
          strcmp(tz, "JST-9") == 0);
    CHECK(getenv("TZ") && strcmp(getenv("TZ"), "JST-9") == 0);
    swipe_back();
    settle();
    CHECK(has_label(lv_screen_active(), "Japan"));
    /* The zones added to Brookesia's list keep the right local time in winter
     * and summer: 12:00 UTC on 15 January and on 15 July 2026. */
    {
        const struct {
            const char *name;
            int winter, summer;
        } expect[] = {{"London", 12, 13}, {"Panama", 7, 7}};
        for (size_t k = 0; k < sizeof expect / sizeof expect[0]; k++) {
            const char *posix = NULL;
            for (size_t i = 0; i < solis_time_zone_count; i++) {
                if (strcmp(solis_time_zones[i].name, expect[k].name) == 0) {
                    posix = solis_time_zones[i].posix;
                }
            }
            CHECK(posix);
            setenv("TZ", posix, 1);
            tzset();
            time_t winter = 1768478400,
                   summer =
                       1784116800; /* 2026-01-15 and 2026-07-15, 12:00 UTC */
            struct tm local;
            CHECK(localtime_r(&winter, &local)->tm_hour == expect[k].winter);
            CHECK(localtime_r(&summer, &local)->tm_hour == expect[k].summer);
        }
        setenv("TZ", "JST-9", 1); /* back to what the tests set above */
        tzset();
    }
    /* Brightness: applied and saved. */
    solis_settings_set_brightness(40, true);
    int32_t stored = 0;
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "brightness", &stored) &&
          stored == 40);
    /* Back goes up a page at a time; from the list, out of the app. */
    swipe_back();
    settle();
    CHECK(has_label(lv_screen_active(), "Date & Time") &&
          !has_label(lv_screen_active(), "24-Hour Time"));
    swipe_back();
    settle();
    CHECK(has_label(lv_screen_active(), "Bluetooth"));
    swipe_back();
    settle();
    CHECK(solis_launcher_current() == NULL);
    solis_launcher_close_all();
    settle();

    /* Wi-Fi: off until turned on, and nothing saved. */
    char ssid[SOLIS_WIFI_SSID_MAX + 1] = "";
    solis_status_t status;
    solis_platform_status(&status);
    CHECK(status.wifi_level == -1); /* off: no Wi-Fi icon in the status bar */
    solis_launcher_open(&settings_app);
    settle();
    CHECK(has_label(lv_screen_active(), "Off"));
    CHECK(tap_text("Wi-Fi"));
    settle();
    CHECK(!find_label(lv_screen_active(), "Nearby networks"));
    /* Turning it on saves that, and searches. */
    lv_obj_t *toggle = find_class(lv_screen_active(), &lv_switch_class);
    CHECK(toggle);
    tap_obj(toggle);
    settle();
    CHECK(solis_settings_wifi_enabled());
    int32_t wifi_on = 0;
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "wifi_on", &wifi_on) &&
          wifi_on == 1);
    CHECK(has_label(lv_screen_active(), "Searching for networks..."));
    run_ms(1500); /* the page redraws itself when the scan is done */
    CHECK(has_label(lv_screen_active(), "Nearby networks"));
    CHECK(has_label(lv_screen_active(), "Solis Home"));
    CHECK(has_label(lv_screen_active(), "Cafe Libre"));
    /* A secured network asks for its password. Too short is refused at once. */
    CHECK(tap_text("Solis Home"));
    settle();
    CHECK(enter_password("short"));
    run_ms(50);
    CHECK(has_label(lv_screen_active(),
                    "Wi-Fi passwords have 8 to 63 characters."));
    /* A wrong one fails, says so, and saves nothing. */
    CHECK(enter_password("wrongpassword"));
    run_ms(1500);
    CHECK(has_label(lv_screen_active(),
                    "Couldn't join. Check the password and try again."));
    CHECK(!saved_network(ssid, sizeof ssid));
    /* The right one joins, is saved, and the Wi-Fi page shows it connected. */
    CHECK(enter_password("solis1234"));
    run_ms(1500);
    CHECK(solis_platform_wifi_state(ssid, sizeof ssid) ==
              SOLIS_WIFI_CONNECTED &&
          strcmp(ssid, "Solis Home") == 0);
    CHECK(saved_network(ssid, sizeof ssid) && strcmp(ssid, "Solis Home") == 0);
    CHECK(has_label(lv_screen_active(), "Connected"));
    CHECK(has_label(lv_screen_active(), "Forget this network"));
    solis_platform_status(&status);
    CHECK(status.wifi_level ==
          3); /* a strong signal: three bars in the status bar */
    /* Back goes from the password page to Wi-Fi, then to the list, which names the network. */
    swipe_back();
    settle();
    CHECK(has_label(lv_screen_active(), "Settings"));
    CHECK(has_label(lv_screen_active(), "Solis Home"));
    /* Forgetting erases it and disconnects. */
    CHECK(tap_text("Wi-Fi"));
    settle();
    CHECK(tap_text("Forget this network"));
    settle();
    CHECK(!saved_network(ssid, sizeof ssid));
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_IDLE);
    /* An open network joins with no password page, and is saved too. */
    CHECK(tap_text("Cafe Libre"));
    run_ms(1500);
    CHECK(!find_class(lv_screen_active(), &lv_keyboard_class));
    CHECK(saved_network(ssid, sizeof ssid) && strcmp(ssid, "Cafe Libre") == 0);
    /* Joining another network puts it first only once it works. */
    CHECK(tap_text("Solis Home"));
    settle();
    CHECK(enter_password("solis1234"));
    run_ms(1500);
    CHECK(saved_network(ssid, sizeof ssid) && strcmp(ssid, "Solis Home") == 0);
    solis_launcher_close_all();
    settle();

    /* About shows the network, and follows it while the page is open. */
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("About"));
    settle();
    CHECK(has_label(lv_screen_active(), "Solis Home"));
    CHECK(has_label(lv_screen_active(), "192.168.100.142"));
    CHECK(
        has_label(lv_screen_active(), "2001:db8:85a3:8d3:1319:8a2e:3a70:7348"));
    solis_platform_wifi_disconnect();
    settle();
    CHECK(has_label(lv_screen_active(), "Not connected"));
    CHECK(!has_label(lv_screen_active(), "192.168.100.142"));
    solis_settings_wifi_join("Solis Home", NULL);
    run_ms(1500);
    CHECK(has_label(lv_screen_active(), "192.168.100.142"));
    solis_launcher_close_all();
    settle();

    /* The router goes off for a long time: the watch keeps trying, and is back
     * within the longest wait of the router's return. */
    sim_wifi_routers(false);
    run_ms(2000);
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_FAILED);
    run_ms(10 * 60 * 1000);
    CHECK(solis_platform_wifi_state(NULL, 0) != SOLIS_WIFI_CONNECTED);
    sim_wifi_routers(true);
    run_ms(SOLIS_WIFI_RETRY_MAX_MS + 5000);
    CHECK(solis_platform_wifi_state(ssid, sizeof ssid) ==
              SOLIS_WIFI_CONNECTED &&
          strcmp(ssid, "Solis Home") == 0);
    /* Having connected, the next wait is the short one again. */
    sim_wifi_routers(false);
    run_ms(2000);
    sim_wifi_routers(true);
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_FAILED);
    run_ms(SOLIS_WIFI_RETRY_MIN_MS + 5000);
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_CONNECTED);
    /* A mistyped password for another network: back to the saved one. */
    solis_settings_wifi_join("Neighbour 5G", "wrongpassword");
    run_ms(2000);
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_FAILED);
    run_ms(SOLIS_WIFI_RETRY_MIN_MS + 5000);
    CHECK(solis_platform_wifi_state(ssid, sizeof ssid) ==
              SOLIS_WIFI_CONNECTED &&
          strcmp(ssid, "Solis Home") == 0);
    /* Disconnecting on purpose stays disconnected. */
    solis_platform_wifi_disconnect();
    run_ms(SOLIS_WIFI_RETRY_MAX_MS + 5000);
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_IDLE);
    /* The router isn't ready when Wi-Fi comes on. */
    solis_settings_set_wifi_enabled(false);
    sim_wifi_routers(false);
    solis_settings_set_wifi_enabled(true);
    run_ms(2000);
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_FAILED);
    sim_wifi_routers(true);
    run_ms(SOLIS_WIFI_RETRY_MIN_MS + 5000);
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_CONNECTED);
    settle();

    /* Several saved networks. The one in use goes out of range: the watch joins
     * the other by itself, in a few seconds, and remembers both. */
    CHECK(solis_settings_wifi_saved_count() == 2);
    CHECK(connected_to("Solis Home"));
    sim_wifi_network("Solis Home", false);
    run_ms(6000);
    CHECK(connected_to("Cafe Libre"));
    CHECK(strcmp(solis_settings_wifi_saved(0), "Cafe Libre") == 0);
    CHECK(strcmp(solis_settings_wifi_saved(1), "Solis Home") == 0);
    /* The first coming back changes nothing while this one works. */
    sim_wifi_network("Solis Home", true);
    run_ms(SOLIS_WIFI_RETRY_MAX_MS);
    CHECK(connected_to("Cafe Libre"));
    sim_wifi_network("Cafe Libre", false);
    run_ms(6000);
    CHECK(connected_to("Solis Home")); /* with its password */
    /* None in range, then one, while the screen is off: turning it on looks at
     * once, however long the wait had become. */
    sim_wifi_network("Solis Home", false);
    run_ms(10 * 60 * 1000);
    CHECK(solis_settings_wifi_looking());
    solis_screen_set_on(false);
    run_ms(SOLIS_WIFI_RETRY_MAX_MS + 3000); /* just searched */
    while (solis_platform_wifi_scanning()) {
        run_ms(50);
    }
    run_ms(500);
    sim_wifi_network("Cafe Libre", true);
    solis_screen_set_on(true);
    run_ms(4000);
    CHECK(connected_to("Cafe Libre"));
    /* The strongest first, and the next if that one refuses: its password
     * changed. It stays saved. */
    sim_wifi_network("Solis Home", true);
    sim_wifi_refuse("Solis Home", true);
    sim_wifi_network("Cafe Libre", false);
    run_ms(2000);
    sim_wifi_network("Cafe Libre", true);
    run_ms(SOLIS_WIFI_RETRY_MIN_MS + 8000);
    CHECK(connected_to("Cafe Libre"));
    CHECK(solis_settings_wifi_is_saved("Solis Home"));
    sim_wifi_refuse("Solis Home", false);
    solis_settings_wifi_join("Solis Home", NULL);
    run_ms(2000);
    CHECK(connected_to("Solis Home"));
    /* Forgetting the one in use moves to another. */
    solis_settings_wifi_forget("Solis Home");
    run_ms(4000);
    CHECK(connected_to("Cafe Libre"));
    CHECK(solis_settings_wifi_saved_count() == 1);
    solis_settings_wifi_join("Solis Home", "solis1234");
    run_ms(2000);
    CHECK(connected_to("Solis Home"));
    /* Disconnect stays off all of them. */
    solis_settings_wifi_disconnect();
    run_ms(SOLIS_WIFI_RETRY_MAX_MS + 5000);
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_IDLE);
    solis_settings_wifi_join("Solis Home", NULL);
    run_ms(2000);

    /* Auto-join off: never by itself, not even the last one used... */
    CHECK(solis_settings_wifi_auto_join("Solis Home") &&
          solis_settings_wifi_auto_join("Cafe Libre"));
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Wi-Fi"));
    settle();
    CHECK(tap_text("Saved networks"));
    settle();
    CHECK(tap_text("Solis Home"));
    settle();
    CHECK(flip_switch("Auto-join", 0));
    CHECK(!solis_settings_wifi_auto_join("Solis Home"));
    CHECK(connected_to("Solis Home")); /* it stays on it */
    solis_settings_set_wifi_enabled(false);
    solis_settings_set_wifi_enabled(true);
    run_ms(2000);
    CHECK(connected_to("Cafe Libre"));
    /* ...nor searching, though it's the strongest in range... */
    sim_wifi_network("Cafe Libre", false);
    run_ms(SOLIS_WIFI_RETRY_MAX_MS + 5000);
    CHECK(!connected_to("Solis Home") && solis_settings_wifi_looking());
    /* ...but tapping it works, and it's still off afterwards. */
    CHECK(tap_text("Join"));
    run_ms(2000);
    CHECK(connected_to("Solis Home"));
    CHECK(strcmp(solis_settings_wifi_saved(0), "Solis Home") == 0);
    CHECK(!solis_settings_wifi_auto_join("Solis Home"));
    /* It's lost: with no other, the watch stops looking. */
    solis_settings_wifi_set_auto_join("Cafe Libre", false);
    sim_wifi_network("Solis Home", false);
    run_ms(4000);
    sim_wifi_network("Solis Home", true);
    sim_wifi_network("Cafe Libre", true);
    run_ms(SOLIS_WIFI_RETRY_MAX_MS + 5000);
    CHECK(!connected_to("Solis Home") && !connected_to("Cafe Libre"));
    CHECK(!solis_settings_wifi_looking());
    /* Kept over a restart, which joins nothing. */
    solis_ui_deinit();
    solis_platform_wifi_enable(false);
    solis_ui_init();
    run_ms(SOLIS_WIFI_RETRY_MAX_MS);
    CHECK(solis_settings_wifi_saved_count() == 2);
    CHECK(!solis_settings_wifi_auto_join("Solis Home") &&
          !solis_settings_wifi_auto_join("Cafe Libre"));
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_IDLE);
    /* Turned on again, it's looked for at once; off while being joined, it's
     * left. */
    solis_settings_wifi_set_auto_join("Solis Home", true);
    for (int i = 0; i < 100 && solis_platform_wifi_state(NULL, 0) !=
                                   SOLIS_WIFI_CONNECTING; i++) {
        run_ms(50);
    }
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_CONNECTING);
    solis_settings_wifi_set_auto_join("Solis Home", false);
    run_ms(5000);
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_IDLE);
    solis_settings_wifi_set_auto_join("Cafe Libre", true);
    solis_settings_wifi_set_auto_join("Solis Home", true);
    run_ms(5000);
    CHECK(connected_to("Solis Home"));

    /* The Wi-Fi page: the signal follows the network without a redraw. */
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Wi-Fi"));
    settle();
    CHECK(has_label(lv_screen_active(), "Strong, -48 dBm"));
    lv_obj_t *strength = find_class(lv_screen_active(), &lv_bar_class);
    CHECK(strength && lv_bar_get_value(strength) == 100);
    sim_wifi_signal("Solis Home", -82);
    run_ms(8000);
    CHECK(has_label(lv_screen_active(), "Very weak, -82 dBm"));
    sim_wifi_signal("Solis Home", -48);
    run_ms(8000);
    CHECK(has_label(lv_screen_active(), "Strong, -48 dBm"));
    /* The saved networks: each can be joined or forgotten. */
    CHECK(tap_text("Saved networks"));
    settle();
    CHECK(has_label(lv_screen_active(), "Connected") &&
          has_label(lv_screen_active(), "In range"));
    CHECK(tap_text("Cafe Libre"));
    settle();
    CHECK(tap_text("Join"));
    run_ms(2000);
    CHECK(connected_to("Cafe Libre"));
    CHECK(has_label(lv_screen_active(), "Good, -63 dBm"));
    CHECK(tap_text("Saved networks"));
    settle();
    CHECK(tap_text("Cafe Libre"));
    settle();
    CHECK(tap_text("Forget this network"));
    run_ms(4000);
    CHECK(!solis_settings_wifi_is_saved("Cafe Libre"));
    CHECK(connected_to("Solis Home"));
    solis_launcher_close_all();
    settle();

    /* Phone setup: form decoding, as the page sends it. */
    char field[SOLIS_WIFI_PASSWORD_MAX + 1];
    CHECK(solis_portal_form_value("a=1&ssid=My+Home%21&password=", "ssid",
                                  field, sizeof field) &&
          strcmp(field, "My Home!") == 0);
    CHECK(solis_portal_form_value("a=1&ssid=x&password=", "password", field,
                                  sizeof field) &&
          field[0] == '\0');
    CHECK(!solis_portal_form_value("a=1&ssid=x", "password", field,
                                   sizeof field));
    CHECK(!solis_portal_form_value("ssid=toolongforthisbuffer", "ssid", field,
                                   8));
    CHECK(solis_portal_form_value("ssid=50%", "ssid", field, sizeof field) &&
          strcmp(field, "50%") == 0);

    /* The hotspot starts from Wi-Fi, and the watch shows how to join it. */
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Wi-Fi"));
    settle();
    CHECK(tap_text("Set up from phone"));
    settle();
    const solis_portal_t *hotspot = solis_settings_portal();
    CHECK(hotspot && strlen(hotspot->password) == 10);
    CHECK(has_label(lv_screen_active(), hotspot->ssid));
    CHECK(has_label(lv_screen_active(), hotspot->password));
    CHECK(find_class(lv_screen_active(), &lv_qrcode_class));
    CHECK(has_label(lv_screen_active(), "Waiting for your phone"));
    /* The page, and the redirect that makes phones open it. */
    static char reply[4096];
    CHECK(sim_portal_request("GET", "/", NULL, reply, sizeof reply) == 200 &&
          strstr(reply, "<title>Solis Wi-Fi setup</title>"));
    CHECK(sim_portal_request("GET", "/generate_204", NULL, NULL, 0) == 303);
    CHECK(sim_portal_request("GET", "/hotspot-detect.html", NULL, NULL, 0) ==
          303);
    run_ms(1500); /* the scan started with the hotspot */
    CHECK(sim_portal_request("GET", "/networks", NULL, reply, sizeof reply) ==
              200 &&
          strstr(reply,
                 "{\"ssid\":\"Solis Home\",\"rssi\":-48,\"secure\":true}"));
    settle();
    CHECK(has_label(lv_screen_active(), "Phone connected"));
    /* Bad input is refused, and nothing is tried. */
    CHECK(sim_portal_request("POST", "/join", "ssid=Solis+Home&password=short",
                             reply, sizeof reply) == 400 &&
          strstr(reply, "8 to 63"));
    CHECK(sim_portal_request("POST", "/join", "password=solis1234", NULL, 0) ==
          400);
    /* A wrong password: the join fails, nothing is saved, and the hotspot stays for another try. */
    solis_settings_wifi_forget("Solis Home");
    CHECK(sim_portal_request("POST", "/join",
                             "ssid=Solis+Home&password=wrongpassword", NULL,
                             0) == 200);
    run_ms(1500);
    CHECK(sim_portal_request("GET", "/status", NULL, reply, sizeof reply) ==
              200 &&
          strcmp(reply, "{\"state\":\"failed\",\"ssid\":\"Solis Home\"}") == 0);
    CHECK(has_label(lv_screen_active(), "Couldn't join Solis Home"));
    CHECK(!solis_settings_wifi_is_saved("Solis Home"));
    CHECK(solis_settings_portal());
    /* The right one (form-encoded, as browsers send it) joins and is saved... */
    CHECK(sim_portal_request("POST", "/join",
                             "ssid=Solis+Home&password=solis%31234", NULL,
                             0) == 200);
    run_ms(1500);
    CHECK(sim_portal_request("GET", "/status", NULL, reply, sizeof reply) ==
              200 &&
          strcmp(reply, "{\"state\":\"connected\",\"ssid\":\"Solis Home\"}") ==
              0);
    CHECK(saved_network(ssid, sizeof ssid) && strcmp(ssid, "Solis Home") == 0);
    CHECK(has_label(lv_screen_active(), "Joined Solis Home"));
    /* ...and the hotspot stays a few seconds, for the page to show it, then closes. */
    CHECK(solis_settings_portal());
    run_ms(SOLIS_PORTAL_LINGER_MS);
    CHECK(!solis_settings_portal());
    CHECK(has_label(lv_screen_active(),
                    "Current network")); /* back on the Wi-Fi page */
    /* The hotspot lives only while its page is shown: back closes it... */
    CHECK(tap_text("Set up from phone"));
    settle();
    CHECK(solis_settings_portal());
    swipe_back();
    settle();
    CHECK(!solis_settings_portal());
    /* It's called after the watch, whose name is typed in About. */
    CHECK(strcmp(solis_settings_name(), "Solis") == 0);
    solis_launcher_close_all();
    settle();
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("About"));
    settle();
    CHECK(has_label(lv_screen_active(), "Solis"));
    CHECK(tap_text("Name"));
    settle();
    lv_obj_t *typed = find_class(lv_screen_active(), &lv_textarea_class);
    lv_obj_t *name_keys = find_class(lv_screen_active(), &lv_keyboard_class);
    CHECK(typed && name_keys);
    CHECK(strcmp(lv_textarea_get_text(typed), "Solis") == 0);
    CHECK(!lv_textarea_get_password_mode(typed));
    /* The keyboard key, and going back, leave it as it was. */
    lv_textarea_set_text(typed, "Nobody");
    lv_obj_send_event(name_keys, LV_EVENT_CANCEL, NULL);
    settle();
    CHECK(has_label(lv_screen_active(), "Solis"));
    CHECK(strcmp(solis_settings_name(), "Solis") == 0);
    CHECK(tap_text("Name"));
    settle();
    typed = find_class(lv_screen_active(), &lv_textarea_class);
    name_keys = find_class(lv_screen_active(), &lv_keyboard_class);
    lv_textarea_set_text(typed, "");
    lv_textarea_add_text(typed, "The longest name there can be, and more");
    CHECK(strlen(lv_textarea_get_text(typed)) == SOLIS_NAME_MAX);
    lv_textarea_set_text(typed, " Ana's watch ");
    lv_obj_send_event(name_keys, LV_EVENT_READY, NULL);
    settle();
    CHECK(has_label(lv_screen_active(), "Ana's watch"));
    solis_ui_deinit();
    solis_ui_init();
    settle();
    CHECK(strcmp(solis_settings_name(), "Ana's watch") == 0);
    run_ms(3000); /* Wi-Fi joins again */
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Wi-Fi"));
    settle();
    CHECK(tap_text("Set up from phone"));
    settle();
    CHECK(has_label(lv_screen_active(), "Ana's watch-SIM"));
    swipe_back();
    settle();
    solis_settings_set_name("");
    CHECK(strcmp(solis_settings_name(), "Solis") == 0);
    /* ...so does the app going to the background... */
    CHECK(tap_text("Set up from phone"));
    settle();
    solis_launcher_home();
    settle();
    CHECK(!solis_settings_portal());
    /* ...and five minutes without a submission. */
    solis_launcher_open(
        &settings_app); /* comes back on Wi-Fi, not on the setup page */
    settle();
    CHECK(!solis_settings_portal());
    CHECK(tap_text("Set up from phone"));
    settle();
    run_ms(SOLIS_PORTAL_IDLE_MS - 1000);
    CHECK(solis_settings_portal());
    run_ms(1500);
    CHECK(!solis_settings_portal());
    /* Turning Wi-Fi off closes it too. */
    CHECK(tap_text("Set up from phone"));
    settle();
    solis_settings_set_wifi_enabled(false);
    CHECK(!solis_settings_portal());
    solis_settings_set_wifi_enabled(
        true); /* and rejoins Solis Home, for the restart below */
    run_ms(1500);
    solis_launcher_close_all();
    settle();

    /* Sound: the default volume, applied at startup. */
    CHECK(sim_volume() == SOLIS_SETTINGS_DEFAULT_VOLUME);
    solis_launcher_open(&settings_app);
    settle();
    CHECK(has_label(lv_screen_active(), "60%"));
    CHECK(tap_text("Sound"));
    settle();
    CHECK(has_label(lv_screen_active(), "Volume"));
    /* The test sound plays. */
    int played = sim_sounds_played();
    CHECK(tap_text("Play test sound"));
    CHECK(sim_sounds_played() == played + 1);
    /* Mute silences it, is saved, and keeps the level to come back to. */
    tap_obj(find_class(lv_screen_active(), &lv_switch_class));
    settle();
    CHECK(solis_settings_muted() && sim_volume() == 0);
    int32_t muted = 0;
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "mute", &muted) && muted == 1);
    CHECK(has_label(lv_screen_active(), "Muted"));
    CHECK(!has_label(lv_screen_active(), "Play test sound"));
    tap_obj(find_class(lv_screen_active(), &lv_switch_class));
    settle();
    CHECK(!solis_settings_muted() &&
          sim_volume() == SOLIS_SETTINGS_DEFAULT_VOLUME);
    /* Dragging the slider changes the volume; letting go saves it and plays the chime. */
    lv_obj_t *volume_slider = find_class(lv_screen_active(), &lv_slider_class);
    CHECK(volume_slider);
    lv_area_t track;
    lv_obj_get_coords(volume_slider, &track);
    played = sim_sounds_played();
    int32_t knob_x =
        track.x1 + (track.x2 - track.x1) * SOLIS_SETTINGS_DEFAULT_VOLUME / 100;
    drag((lv_point_t){knob_x, (track.y1 + track.y2) / 2},
         -(knob_x - track.x1) / 2, 0, 0);
    settle();
    int32_t volume_saved = -1;
    CHECK(solis_settings_volume() < SOLIS_SETTINGS_DEFAULT_VOLUME);
    CHECK(sim_volume() == solis_settings_volume());
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "volume", &volume_saved) &&
          volume_saved == solis_settings_volume());
    CHECK(sim_sounds_played() == played + 1);
    swipe_back();
    settle();
    char percent_text[8];
    snprintf(percent_text, sizeof percent_text, "%d%%",
             solis_settings_volume());
    CHECK(has_label(lv_screen_active(), percent_text));
    solis_launcher_close_all();
    settle();

    /* Battery. Unplugging shows everywhere at once: About went on saying
     * "charging" until it was opened again. */
    played = sim_sounds_played();
    sim_battery(35, true, true);
    run_ms(600);
    CHECK(sim_sounds_played() == played + 1 &&
          sim_last_sound() == SOLIS_SOUND_CHARGING);
    run_ms(SOLIS_BATTERY_CHARGING_MS + 1500); /* the charging screen */
    sim_battery(36, true, true);
    run_ms(2000);
    sim_battery(35, true, true);
    run_ms(2000);
    CHECK(sim_sounds_played() == played + 1); /* once per connection */
    /* The sounds start and end in silence (no click), and are never too loud
     * for a sample. */
    int peaks[2];
    for (int sound = SOLIS_SOUND_CHIME; sound <= SOLIS_SOUND_CHARGING;
         sound++) {
        int count = solis_chime_samples(sound), peak = 0;
        CHECK(count <= SOLIS_CHIME_MAX_SAMPLES);
        for (int i = 0; i < count; i++) {
            peak = LV_MAX(peak, LV_ABS(solis_chime_sample(sound, i)));
        }
        CHECK(peak > 3000 && peak < 32000);
        peaks[sound] = peak;
        CHECK(solis_chime_sample(sound, 0) == 0);
        CHECK(LV_ABS(solis_chime_sample(sound, count - 1)) < 50);
    }
    CHECK(peaks[SOLIS_SOUND_CHARGING] * 2 < peaks[SOLIS_SOUND_CHIME]);
    /* The charging sound is one swell: up, then down, never up again. */
    double before = 0;
    int turns = 0, rising = 1;
    const int window = SOLIS_CHIME_RATE / 20;
    for (int i = 0; i + window <= solis_chime_samples(SOLIS_SOUND_CHARGING);
         i += window) {
        double sum = 0;
        for (int k = 0; k < window; k++) {
            double sample = solis_chime_sample(SOLIS_SOUND_CHARGING, i + k);
            sum += sample * sample;
        }
        if (rising ? sum < before : sum > before) {
            rising = !rising;
            turns++;
        }
        before = sum;
    }
    CHECK(turns == 1);
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("About"));
    settle();
    CHECK(has_label(lv_screen_active(), "35%, charging"));
    sim_battery(35, false, false);
    run_ms(1000);
    CHECK(has_label(lv_screen_active(), "35%"));
    CHECK(!has_label(lv_screen_active(), "35%, charging"));
    swipe_back();
    settle();
    swipe_back();
    settle();
    CHECK(tap_text("Battery"));
    settle();
    CHECK(has_label(lv_screen_active(), "On battery"));
    /* That charge added nothing, so it isn't the last charge. */
    run_ms(1000);
    CHECK(has_label(lv_screen_active(), "None recorded yet"));
    /* A charge lasts until the cable is out, even once full... */
    sim_battery(35, true, true);
    run_ms(2000);
    CHECK(has_label(lv_screen_active(), "Charging"));
    sim_battery(100, true, false);
    run_ms(2000);
    CHECK(has_label(lv_screen_active(), "Fully charged"));
    CHECK(has_label(lv_screen_active(), "None recorded yet"));
    sim_battery(100, false, false);
    run_ms(2000);
    CHECK(has_label(lv_screen_active(), "On battery"));
    CHECK(has_label(lv_screen_active(), "Last charged to 100%"));
    CHECK(has_label(lv_screen_active(), "+65%, Just now"));
    /* ...and its age moves on while the page is open. */
    run_ms(2 * 60 * 60 * 1000);
    CHECK(has_label(lv_screen_active(), "+65%, 2 h ago"));
    /* Usage per hour: two hours ago it charged; nothing used since. */
    solis_battery_hour_t hours[SOLIS_BATTERY_HOURS];
    const int newest = SOLIS_BATTERY_HOURS - 1;
    solis_battery_hours(hours);
    CHECK(hours[newest].on_battery && !hours[newest].on_charger);
    CHECK(hours[newest].used == 0);
    CHECK(hours[newest - 2].on_charger);
    CHECK(!hours[0].on_battery && !hours[0].on_charger); /* not known */
    /* Drops add up within the hour; the gauge wavering doesn't. */
    sim_battery(90, false, false);
    run_ms(15 * 60 * 1000);
    for (int i = 0; i < 5; i++) {
        sim_battery(91, false, false);
        run_ms(1000);
        sim_battery(90, false, false);
        run_ms(1000);
    }
    sim_battery(84, false, false);
    run_ms(15 * 60 * 1000);
    solis_battery_hours(hours);
    CHECK(hours[newest].used == 16);
    CHECK(has_label(lv_screen_active(), "16%"));
    CHECK(has_label(lv_screen_active(), "16% used"));
    /* The level, each quarter of an hour. */
    solis_battery_level_t levels[SOLIS_BATTERY_LEVELS];
    const int latest = SOLIS_BATTERY_LEVELS - 1;
    solis_battery_levels(levels);
    CHECK(has_label(lv_screen_active(), "Battery level"));
    CHECK(levels[latest].percent == 84 && !levels[latest].on_charger);
    CHECK(levels[latest - 4].percent == 100);
    CHECK(levels[0].percent == -1);
    /* A failed read changes nothing. */
    sim_battery(-1, false, false);
    run_ms(2000);
    CHECK(has_label(lv_screen_active(), "No battery"));
    solis_battery_hours(hours);
    CHECK(hours[newest].used == 16);
    sim_battery(84, false, false);
    run_ms(1000);

    /* Battery percentage: off by default, saved, and it puts the number in
     * the battery in home's status bar. */
    CHECK(!solis_settings_battery_percentage());
    solis_launcher_home();
    settle();
    CHECK(!shows("84"));
    CHECK(!shows(SOLIS_ICON_LIGHTNING_FILL));
    int32_t width = battery_width("84");
    CHECK(width > 0);
    sim_battery(84, true, true);
    run_ms(1500);
    CHECK(!shows("84") && shows(SOLIS_ICON_LIGHTNING_FILL));
    CHECK(battery_width("84") == width);
    sim_battery(84, false, false);
    run_ms(1500);
    solis_launcher_open(&settings_app);
    settle();
    lv_obj_t *percentage = find_class(lv_screen_active(), &lv_switch_class);
    CHECK(percentage);
    lv_obj_scroll_to_view_recursive(percentage, LV_ANIM_OFF);
    run_ms(50);
    tap_obj(percentage);
    settle();
    int32_t percentage_saved = 0;
    CHECK(solis_settings_battery_percentage());
    CHECK(
        solis_store_get_i32(SOLIS_SETTINGS_NS, "batt_pct", &percentage_saved) &&
        percentage_saved == 1);
    solis_launcher_close_all();
    settle();
    CHECK(shows("84") && battery_width("84") == width);
    CHECK(!shows(SOLIS_ICON_LIGHTNING_FILL));
    sim_battery(84, true, true);
    run_ms(1500);
    CHECK(shows("84") && shows(SOLIS_ICON_LIGHTNING_FILL));
    /* The battery takes the same space with a number, a bolt, or neither. */
    CHECK(battery_width("84") == width);
    /* The clock stays in the middle, whatever is beside it. */
    CHECK(clock_centred());
    sim_battery(-1, false, false);
    run_ms(1500);
    CHECK(!shows("84") && !shows(SOLIS_ICON_LIGHTNING_FILL));
    CHECK(clock_centred());
    sim_battery(84, false, false);
    run_ms(1500);
    CHECK(shows("84") && !shows(SOLIS_ICON_LIGHTNING_FILL));

    /* The UI can be torn down and started again (the simulator's hot reload does this),
     * even mid-transition, leaving nothing of its own behind. */
    solis_launcher_open(&counter_app);
    settle();
    solis_launcher_home();
    settle();
    solis_launcher_open(&about_app);
    settle();
    solis_launcher_recents(); /* still animating when torn down */
    run_ms(50);
    solis_screen_set_on(
        false); /* and with the screen off: deinit turns it back on */
    solis_ui_deinit();
    run_ms(100);
    /* Only the blank screen replacing home (LVGL counts its three layers as screens too). */
    CHECK(screen_count() == screens_at_home);
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
    CHECK(sim_screen_on() && lv_display_is_invalidation_enabled(NULL));
    CHECK(timer_count() ==
          timers_at_home -
              4); /* the status bar's, the screen timeout's, the battery's and
                     the updates' are gone too */
    CHECK(!solis_launcher_is_running(&counter_app));
    CHECK(!solis_launcher_is_running(&about_app));
    CHECK(solis_store_set_i32(SOLIS_SETTINGS_NS, "brightness",
                              55));    /* saved while "off" */
    solis_platform_wifi_enable(false); /* as after a reboot */
    /* As an older version saved it: one network, in two strings. */
    CHECK(solis_store_erase(SOLIS_SETTINGS_NS, "wifi_nets"));
    CHECK(solis_store_set_str(SOLIS_SETTINGS_NS, "wifi_ssid", "Solis Home"));
    CHECK(solis_store_set_str(SOLIS_SETTINGS_NS, "wifi_pass", "solis1234"));
    solis_platform_set_volume(100);
    CHECK(solis_store_set_i32(SOLIS_SETTINGS_NS, "volume", 25));
    /* An hour later, and the clock isn't set until the network sets it. */
    sim_clock(60 * 60, false);
    sim_battery(60, false, false);
    solis_ui_init();
    settle();
    run_ms(1500);
    /* Until then the last charge has no age, and the history starts again... */
    solis_battery_charge_t charged;
    CHECK(solis_battery_last_charge(&charged));
    CHECK(charged.from == 35 && charged.to == 100 && charged.age_s == -1);
    solis_battery_hours(hours);
    CHECK(hours[newest].on_battery && hours[newest].used == 0);
    CHECK(!hours[newest - 1].on_battery && !hours[newest - 1].on_charger);
    /* ...then the saved history goes back in its place, with its gap. */
    sim_clock(60 * 60, true);
    run_ms(1500);
    CHECK(solis_battery_last_charge(&charged) && charged.age_s >= 60 * 60);
    solis_battery_hours(hours);
    CHECK(hours[newest].used == 0 && hours[newest - 1].used == 16);
    solis_battery_levels(levels);
    CHECK(levels[latest].percent == 60 && levels[latest - 1].percent == -1);
    CHECK(levels[latest - 4].percent == 84 || levels[latest - 5].percent == 84);
    CHECK(solis_settings_battery_percentage());
    /* Wi-Fi comes back on by itself and rejoins the saved network. */
    CHECK(solis_platform_wifi_state(ssid, sizeof ssid) ==
              SOLIS_WIFI_CONNECTED &&
          strcmp(ssid, "Solis Home") == 0);
    CHECK(solis_settings_brightness() ==
          55); /* settings are applied at startup */
    CHECK(sim_volume() == 25);
    CHECK(strcmp(getenv("TZ"), "JST-9") == 0);
    CHECK(screen_count() == screens_at_home);
    CHECK(timer_count() ==
          timers_at_home + 1); /* Wi-Fi is on now: its retry timer */
    CHECK(tap_text("Counter"));
    settle();
    CHECK(solis_launcher_current() == &counter_app);
    solis_launcher_close_all();
    settle();

    /* The low battery alert: on the way down past 20%, over whatever shows. */
    solis_settings_set_brightness(60, true);
    const uint32_t top_children = lv_obj_get_child_count(lv_layer_top());
    sim_battery(21, false, false);
    run_ms(1500);
    CHECK(!solis_battery_alert_visible());
    sim_battery(20, false, false);
    run_ms(1500);
    CHECK(solis_battery_alert_visible());
    CHECK(has_label(lv_layer_top(), "20% of battery remaining"));
    /* It catches every touch: the app under it doesn't open. */
    CHECK(tap_text("Counter"));
    settle();
    CHECK(solis_launcher_current() == NULL);
    tap_obj(find_label(lv_layer_top(), "Close"));
    settle();
    CHECK(!solis_battery_alert_visible());
    CHECK(lv_obj_get_child_count(lv_layer_top()) == top_children);
    CHECK(!solis_settings_low_power());
    /* Once: not again as the gauge wavers, or as it goes on down... */
    sim_battery(21, false, false);
    run_ms(1500);
    sim_battery(19, false, false);
    run_ms(1500);
    CHECK(!solis_battery_alert_visible());
    /* ...until 10%. It lights a dark screen, which goes dark again even with
     * Auto-lock at Never, and the alert is still there on waking. */
    CHECK(solis_settings_screen_timeout() == 0);
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    CHECK(!solis_screen_is_on());
    sim_battery(10, false, false);
    run_ms(1500);
    CHECK(solis_battery_alert_visible() && solis_screen_is_on());
    run_ms(SOLIS_BATTERY_ALERT_LIT_MS + 500);
    CHECK(solis_battery_alert_visible() && !solis_screen_is_on());
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    run_ms(SOLIS_BATTERY_ALERT_LIT_MS * 2); /* woken by hand: stays on */
    CHECK(solis_screen_is_on());
    /* Its button turns on Low Power Mode: half as bright, the screen off after
     * 15 s, and both choices kept. */
    CHECK(sim_brightness() == 60);
    tap_obj(find_label(lv_layer_top(), "Low Power Mode"));
    settle();
    int32_t low_power_saved = 0;
    CHECK(!solis_battery_alert_visible() && solis_settings_low_power());
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "low_power",
                              &low_power_saved) &&
          low_power_saved == 1);
    CHECK(sim_brightness() == 30 && solis_settings_brightness() == 60);
    run_ms(16000);
    CHECK(!solis_screen_is_on() && solis_settings_screen_timeout() == 0);
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    /* A charge turns it off at 80%, and not before. */
    sim_battery(79, true, true);
    run_ms(1500);
    CHECK(solis_settings_low_power());
    sim_battery(80, true, true);
    run_ms(1500);
    CHECK(!solis_settings_low_power() && sim_brightness() == 60);
    /* Turned on above that, it stays on. */
    solis_settings_set_low_power(true);
    sim_battery(85, true, true);
    run_ms(1500);
    CHECK(solis_settings_low_power());
    solis_settings_set_low_power(false);
    /* After a charge the alert comes again; 10% and 20% passed at once is one
     * alert. BOOT closes it and does nothing else, and so does the charger. */
    sim_battery(25, false, false);
    run_ms(1500);
    sim_battery(8, false, false);
    run_ms(1500);
    CHECK(has_label(lv_layer_top(), "8% of battery remaining"));
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_DOUBLE);
    settle();
    CHECK(!solis_battery_alert_visible() && !solis_launcher_recents_visible());
    sim_battery(25, true, true);
    run_ms(1500);
    sim_battery(25, false, false);
    run_ms(1500);
    sim_battery(20, false, false);
    run_ms(1500);
    CHECK(solis_battery_alert_visible());
    sim_battery(20, true, true);
    run_ms(1500);
    CHECK(!solis_battery_alert_visible());
    /* Unplugged while already low: nothing new to say. */
    sim_battery(20, false, false);
    run_ms(1500);
    CHECK(!solis_battery_alert_visible());

    /* Tapping a bar shows its time and value; again, and it's back. */
    sim_battery(84, true, true); /* a new slot of known values to look at */
    run_ms(1500);
    sim_battery(84, false, false);
    run_ms(SOLIS_BATTERY_SLOT_S * 1000);
    sim_battery(77, false, false);
    run_ms(1500);
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Battery"));
    settle();
    lv_obj_t *levels_card =
        lv_obj_get_parent(find_label(lv_screen_active(), "Battery level"));
    lv_obj_t *level_bars = lv_obj_get_child(levels_card, 2);
    lv_obj_t *picked = lv_obj_get_child(levels_card, 1);
    lv_obj_scroll_to_view_recursive(level_bars, LV_ANIM_OFF);
    run_ms(50);
    lv_area_t bars;
    lv_obj_get_coords(level_bars, &bars);
    CHECK(strcmp(lv_label_get_text(picked), "") == 0);
    const int32_t middle = (bars.y1 + bars.y2) / 2;
    tap(bars.x2 - 3, middle); /* the newest */
    CHECK(strstr(lv_label_get_text(picked), "-now, 77%"));
    /* Sliding moves it along; the quarter of an hour before was at 84%. */
    drag((lv_point_t){bars.x2 - 40, middle}, 28, 0, 0);
    CHECK(strstr(lv_label_get_text(picked), ", 84%"));
    tap(bars.x2 - 12, middle);
    CHECK(strcmp(lv_label_get_text(picked), "") == 0);
    /* An hour of use: what was used in it, in place of the total. */
    lv_obj_t *use_card =
        lv_obj_get_parent(find_label(lv_screen_active(), "Usage per hour"));
    lv_obj_t *use = lv_obj_get_child(use_card, 1);
    lv_obj_t *use_bars = lv_obj_get_child(use_card, -1);
    lv_obj_scroll_to_view_recursive(use_card, LV_ANIM_OFF);
    run_ms(50);
    lv_obj_get_coords(use_bars, &bars);
    CHECK(strstr(lv_label_get_text(use), "% used"));
    tap(bars.x2 - 10, (bars.y1 + bars.y2) / 2);
    CHECK(strstr(lv_label_get_text(use), "-now, "));
    /* Leaving the page forgets it. */
    swipe_back();
    settle();
    CHECK(tap_text("Battery"));
    settle();
    use_card =
        lv_obj_get_parent(find_label(lv_screen_active(), "Usage per hour"));
    CHECK(strstr(lv_label_get_text(lv_obj_get_child(use_card, 1)), "% used"));
    /* Its switch for Low Power Mode, and Auto-lock showing what's in force. */
    solis_settings_set_low_power(true);
    run_ms(1000);
    CHECK(has_label(lv_screen_active(), "15 seconds"));
    solis_settings_set_low_power(false);
    run_ms(1000);
    CHECK(has_label(lv_screen_active(), "Never"));
    solis_launcher_close_all();
    settle();
    sim_battery(15, false, false); /* an alert showing when it's torn down */
    run_ms(1500);
    CHECK(solis_battery_alert_visible());
    solis_battery_alert_close();

    /* The charging screen: when the cable goes in, for a moment. */
    sim_battery(30, true, true);
    run_ms(1100);
    CHECK(!solis_battery_charging_visible()); /* the sound comes first */
    run_ms(700);
    CHECK(solis_battery_charging_visible());
    CHECK(has_label(lv_layer_top(), "30%"));
    run_ms(SOLIS_BATTERY_CHARGING_MS);
    CHECK(!solis_battery_charging_visible() && solis_screen_is_on());
    sim_battery(31, true, true); /* still in: nothing new */
    run_ms(1500);
    CHECK(!solis_battery_charging_visible());
    /* A touch closes it, and goes no further. */
    sim_battery(31, false, false);
    run_ms(1500);
    sim_battery(31, true, true);
    run_ms(1800);
    CHECK(solis_battery_charging_visible());
    CHECK(tap_text("Counter"));
    settle();
    CHECK(!solis_battery_charging_visible());
    CHECK(solis_launcher_current() == NULL);
    /* Unplugged before the sound is over, it never comes. */
    sim_battery(31, false, false);
    run_ms(1500);
    sim_battery(31, true, true);
    run_ms(700);
    sim_battery(31, false, false);
    for (int i = 0; i < 30; i++) {
        run_ms(100);
        CHECK(!solis_battery_charging_visible());
    }
    /* Muted, there's nothing to wait for. */
    solis_settings_set_muted(true);
    sim_battery(31, true, true);
    run_ms(600);
    CHECK(solis_battery_charging_visible());
    solis_settings_set_muted(false);
    run_ms(SOLIS_BATTERY_CHARGING_MS + 500);
    /* Nor with the charging sound turned off, which the other sounds aren't. */
    sim_battery(31, false, false);
    run_ms(1500);
    CHECK(solis_settings_charging_sound()); /* on at first */
    solis_launcher_open(&settings_app);
    settle();
    while (!has_label(lv_screen_active(), "Bluetooth")) {
        swipe_back();
        settle();
    }
    CHECK(tap_text("Sound"));
    settle();
    CHECK(flip_switch("Charging sound", 0));
    CHECK(!solis_settings_charging_sound());
    int32_t charging_saved = 1;
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "charge_snd",
                              &charging_saved) &&
          charging_saved == 0);
    int sounds_before = sim_sounds_played();
    sim_battery(31, true, true);
    run_ms(600);
    CHECK(solis_battery_charging_visible());
    run_ms(SOLIS_BATTERY_CHARGING_MS + 500);
    CHECK(sim_sounds_played() == sounds_before);
    CHECK(tap_text("Play test sound"));
    CHECK(sim_sounds_played() == sounds_before + 1);
    CHECK(flip_switch("Charging sound", 0));
    sim_battery(31, false, false);
    run_ms(1500);
    sim_battery(31, true, true);
    run_ms(600);
    CHECK(!solis_battery_charging_visible()); /* the sound first, again */
    CHECK(sim_sounds_played() == sounds_before + 2 &&
          sim_last_sound() == SOLIS_SOUND_CHARGING);
    run_ms(SOLIS_BATTERY_CHARGING_MS + 1500);
    solis_launcher_close_all();
    settle();
    /* On a dark screen it fades in dimly, then back to black; it only closes
     * once it's dark, so what's under it is never seen. */
    const int chosen = sim_brightness();
    sim_battery(31, false, false);
    run_ms(1500);
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    run_ms(SOLIS_SCREEN_FADE_OUT_MS + 100);
    CHECK(!sim_screen_on());
    sim_battery(31, true, true);
    while (!solis_battery_charging_visible()) {
        run_ms(50);
    }
    run_ms(SOLIS_SCREEN_FADE_GLANCE_MS + 100);
    CHECK(sim_screen_on());
    CHECK(sim_brightness() > 1 && sim_brightness() < chosen / 2);
    while (solis_battery_charging_visible()) {
        run_ms(50);
        CHECK(solis_battery_charging_visible() || !sim_screen_on());
    }
    CHECK(!solis_screen_is_on());
    /* Woken meanwhile, it fades up the rest of the way and stays on: by raising
     * the watch, by PWR (which doesn't turn it off), or by a touch. */
    for (int way = 0; way < 3; way++) {
        sim_battery(31, false, false);
        run_ms(1500);
        solis_screen_set_on(false);
        run_ms(SOLIS_SCREEN_FADE_OUT_MS + 100);
        sim_battery(31, true, true);
        while (!solis_battery_charging_visible()) {
            run_ms(50);
        }
        run_ms(SOLIS_SCREEN_FADE_GLANCE_MS + 100);
        CHECK(sim_brightness() < chosen);
        if (way == 0) {
            const solis_motion_t down = {.ax = 1.0f}, up = {.az = 1.0f};
            sim_motion_override(&down);
            run_ms(300);
            sim_motion_override(&up);
            run_ms(400);
            sim_motion_override(NULL);
        } else if (way == 1) {
            solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
        } else {
            tap(SOLIS_SCREEN_SIZE / 2, SOLIS_SCREEN_SIZE / 2);
        }
        run_ms(SOLIS_SCREEN_FADE_GLANCE_MS + 200);
        CHECK(solis_screen_is_on() && sim_brightness() == chosen);
        run_ms(SOLIS_BATTERY_CHARGING_MS);
        CHECK(solis_screen_is_on() && !solis_battery_charging_visible());
        CHECK(solis_launcher_current() == NULL);
    }

    /* Time left: from what was used off the charger, once there's enough. */
    sim_battery(90, true, true);
    run_ms(9 * 60 * 60 * 1000); /* everything before is out of the window */
    CHECK(solis_battery_left() == -1);
    sim_battery(90, false, false);
    run_ms(SOLIS_BATTERY_SLOT_S * 1000);
    CHECK(solis_battery_left() == -1); /* nothing used yet */
    for (int i = 1; i <= 8; i++) {     /* 5% each quarter of an hour */
        sim_battery(90 - 5 * i, false, false);
        run_ms(SOLIS_BATTERY_SLOT_S * 1000);
    }
    /* 50% at 20% an hour: two and a half hours, give or take. */
    CHECK(LV_ABS(solis_battery_left() - 9000) < 1500);
    solis_launcher_open(&settings_app);
    settle();
    if (!has_label(lv_screen_active(), "Battery level")) {
        CHECK(tap_text("Battery"));
        settle();
    }
    CHECK(has_label(lv_screen_active(), "About 2 h left") ||
          has_label(lv_screen_active(), "About 3 h left"));
    solis_launcher_close_all();
    settle();

    /* Low Power Mode pauses raise to wake. */
    CHECK(solis_settings_raise_to_wake());
    const solis_motion_t arm_down = {.ax = 1.0f}, looked_at = {.az = 1.0f};
    for (int low = 1; low >= 0; low--) {
        solis_settings_set_low_power(low);
        solis_screen_set_on(false);
        sim_motion_override(&arm_down);
        run_ms(500);
        sim_motion_override(&looked_at);
        run_ms(1000);
        CHECK(solis_screen_is_on() == !low);
    }
    sim_motion_override(NULL);

    /* Holding PWR: the power off screen, from a dark screen too. */
    solis_screen_set_on(false);
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_LONG);
    settle();
    CHECK(solis_power_off_visible() && solis_screen_is_on());
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK); /* cancels, only */
    CHECK(!solis_power_off_visible() && solis_screen_is_on());
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_LONG);
    settle();
    lv_obj_t *cancel = find_label(lv_layer_top(), SOLIS_ICON_X);
    CHECK(cancel);
    tap_obj(cancel);
    settle();
    CHECK(!solis_power_off_visible());
    /* A tap at the far end, or a slide that stops short, does nothing. */
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_LONG);
    settle();
    lv_obj_t *slider = find_class(lv_layer_top(), &lv_slider_class);
    CHECK(slider);
    lv_area_t groove;
    lv_obj_get_coords(slider, &groove);
    const int32_t across = (groove.y1 + groove.y2) / 2;
    const lv_point_t knob = {groove.x1 + 36, across};
    tap(groove.x2 - 20, across);
    settle();
    CHECK(!sim_powered_off() && lv_slider_get_value(slider) == 0);
    drag(knob, 130, 0, 0);
    run_ms(1000);
    CHECK(!sim_powered_off() && lv_slider_get_value(slider) == 0);
    /* All the way does; and it says so if the power stays on. */
    drag(knob, 240, 0, 0);
    CHECK(sim_powered_off());
    CHECK(has_label(lv_layer_top(), "Powering off..."));
    run_ms(SOLIS_POWER_OFF_WAIT_MS + 100);
    CHECK(!has_label(lv_layer_top(), "Powering off..."));
    CHECK(solis_power_off_visible());

    solis_power_off_close();

    /* Date & Time. The clock reads as chosen, everywhere. */
    solis_screen_set_on(true);
    sim_battery(60, false, false);
    solis_launcher_close_all();
    solis_settings_set_time_zone(0); /* UTC */
    solis_platform_set_clock(1798753260); /* 2026-12-31 21:41 UTC */
    run_ms(1500);
    CHECK(has_label(lv_screen_active(), "21:41"));
    char clock_text[16];
    solis_settings_set_24_hour(false);
    CHECK(!strcmp(solis_settings_format_time(0, 5, true, clock_text, 16),
                  "12:05 AM"));
    CHECK(!strcmp(solis_settings_format_time(12, 0, true, clock_text, 16),
                  "12:00 PM"));
    solis_settings_set_24_hour(true);
    solis_launcher_open(&settings_app);
    settle();
    while (!has_label(lv_screen_active(), "Bluetooth")) {
        swipe_back();
        settle();
    }
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("Date & Time"));
    settle();
    CHECK(has_label(lv_screen_active(), "31 Dec, 21:41"));
    CHECK(flip_switch("24-Hour Time", 0));
    CHECK(!solis_settings_24_hour());
    CHECK(has_label(lv_screen_active(), "31 Dec, 9:41 PM"));
    solis_launcher_home();
    run_ms(1500);
    CHECK(has_label(lv_screen_active(), "9:41"));
    solis_launcher_open(&settings_app);
    settle();
    /* Set by hand: only once it isn't automatic. */
    CHECK(solis_settings_time_auto() && sim_time_auto());
    CHECK(tap_text("Now"));
    settle();
    CHECK(has_label(lv_screen_active(), "24-Hour Time"));
    CHECK(flip_switch("Set automatically", 0));
    CHECK(!solis_settings_time_auto() && !sim_time_auto());
    CHECK(tap_text("Now"));
    settle();
    CHECK(has_label(lv_screen_active(), "Set"));
    /* The wheels: 12 AM on 31 February 2028, which is the 29th. */
    lv_obj_t *wheel[6];
    int wheels_found = 0;
    lv_obj_t *set_list =
        lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(
            find_label(lv_screen_active(), "Set"))));
    for (int c = 0; c < 2; c++) {
        lv_obj_t *wheel_row = lv_obj_get_child(set_list, c);
        CHECK(lv_obj_get_child_count(wheel_row) == 3);
        for (int i = 0; i < 3; i++) {
            wheel[wheels_found++] = lv_obj_get_child(wheel_row, i);
        }
    }
    CHECK(lv_roller_get_selected(wheel[0]) == 9); /* it opens at the time now */
    CHECK(lv_roller_get_selected(wheel[1]) == 41);
    CHECK(lv_roller_get_selected(wheel[2]) == 1);
    const uint32_t picked_time[] = {0, 7, 0, 30, 1, 3};
    for (int i = 0; i < 6; i++) {
        lv_roller_set_selected(wheel[i], picked_time[i], LV_ANIM_OFF);
    }
    CHECK(tap_text("Set"));
    settle();
    CHECK(has_label(lv_screen_active(), "29 Feb, 12:07 AM"));
    int64_t set_to;
    CHECK(solis_platform_clock(&set_to) && set_to / 60 == 1835395620 / 60);
    CHECK(flip_switch("Set automatically", 0));
    CHECK(solis_settings_time_auto() && sim_time_auto());

    /* Any city, by region. */
    CHECK(tap_obj_named("Time zone", 1));
    settle();
    CHECK(tap_text("America"));
    settle();
    CHECK(tap_text("New York"));
    settle();
    CHECK(strcmp(solis_settings_city(), "America/New_York") == 0);
    CHECK(strcmp(getenv("TZ"), "EST5EDT,M3.2.0,M11.1.0") == 0);
    CHECK(has_label(lv_screen_active(), "New York"));
    CHECK(has_label(lv_screen_active(), "28 Feb, 7:07 PM"));
    swipe_back();
    settle();

    /* The other way round, for other regions. */
    solis_settings_set_month_first(true);
    run_ms(1000);
    CHECK(has_label(lv_screen_active(), "Feb 28, 7:07 PM"));
    solis_settings_set_month_first(false);

    /* Found by itself: off at first, and it asks nobody until turned on. */
    CHECK(!solis_settings_time_zone_auto() && sim_time_zone_lookups() == 0);
    solis_settings_set_wifi_enabled(false);
    sim_time_zone("America/Panama");
    CHECK(flip_switch("Set automatically", 1));
    CHECK(solis_settings_time_zone_state() == SOLIS_ZONE_NO_WIFI);
    run_ms(5000);
    CHECK(sim_time_zone_lookups() == 0);
    solis_settings_set_wifi_enabled(true); /* rejoins the saved network */
    run_ms(6000);
    CHECK(sim_time_zone_lookups() == 1);
    CHECK(solis_settings_time_zone_state() == SOLIS_ZONE_SET);
    CHECK(strcmp(getenv("TZ"), "EST5") == 0);
    CHECK(has_label(lv_screen_active(), "Panama"));
    CHECK(tap_obj_named("Time zone", 1)); /* not by hand meanwhile */
    settle();
    CHECK(has_label(lv_screen_active(), "24-Hour Time"));
    /* Again once a day; a failure, or nonsense, changes nothing and is tried
     * again sooner. */
    sim_time_zone("<html>");
    run_ms(SOLIS_ZONE_AGAIN_MS + 3000);
    CHECK(sim_time_zone_lookups() == 2);
    CHECK(solis_settings_time_zone_state() == SOLIS_ZONE_FAILED);
    CHECK(strcmp(solis_settings_city(), "America/Panama") == 0);
    sim_time_zone("Europe/Madrid");
    run_ms(SOLIS_ZONE_RETRY_MIN_MS + 3000);
    CHECK(solis_settings_time_zone_state() == SOLIS_ZONE_SET);
    CHECK(has_label(lv_screen_active(), "Madrid"));
    /* Wi-Fi off and on: it asks again. */
    int lookups = sim_time_zone_lookups();
    solis_settings_set_wifi_enabled(false);
    run_ms(2000);
    solis_settings_set_wifi_enabled(true);
    run_ms(5000);
    CHECK(sim_time_zone_lookups() == lookups + 1);
    solis_launcher_close_all();
    settle();
    /* A full list: the one unused for longest makes room. */
    static char names[SOLIS_WIFI_SAVED_MAX + 1][16];
    const char *was = "Cafe Libre";
    for (int i = 0; i <= SOLIS_WIFI_SAVED_MAX; i++) {
        snprintf(names[i], sizeof names[i], "Cafe %d", i);
        sim_wifi_rename(was, names[i]);
        was = names[i];
        solis_settings_wifi_join(was, "");
        run_ms(2000);
        CHECK(connected_to(was));
    }
    sim_wifi_rename(was, "Cafe Libre");
    CHECK(solis_settings_wifi_saved_count() == SOLIS_WIFI_SAVED_MAX);
    CHECK(!solis_settings_wifi_is_saved("Solis Home"));
    CHECK(!solis_settings_wifi_is_saved("Cafe 0"));
    CHECK(solis_settings_wifi_is_saved("Cafe 1"));
    /* All of it is kept. */
    solis_settings_set_charging_sound(false);
    solis_ui_deinit();
    solis_ui_init();
    settle();
    CHECK(!solis_settings_charging_sound());
    solis_settings_set_charging_sound(true);
    CHECK(!solis_settings_24_hour() && solis_settings_time_zone_auto());
    CHECK(strcmp(solis_settings_time_zone_name(), "Madrid") == 0);
    CHECK(strcmp(getenv("TZ"), "CET-1CEST,M3.5.0,M10.5.0/3") == 0);
    solis_settings_set_time_zone_auto(false);
    sim_clock(0, true);
    run_ms(1500);

    /* The settings' other sections. Airplane Mode turns Wi-Fi off, and back on
     * after it. */
    solis_launcher_close_all();
    settle();
    solis_settings_set_wifi_enabled(true);
    run_ms(3000);
    solis_launcher_open(&settings_app);
    settle();
    CHECK(flip_switch("Airplane Mode", 0));
    CHECK(solis_settings_airplane() && !solis_settings_wifi_enabled());
    CHECK(solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_OFF);
    solis_launcher_home();
    run_ms(1500);
    CHECK(shows(SOLIS_ICON_AIRPLANE));
    solis_launcher_open(&settings_app);
    settle();
    CHECK(flip_switch("Airplane Mode", 0));
    CHECK(!solis_settings_airplane() && solis_settings_wifi_enabled());
    solis_launcher_home();
    run_ms(1500);
    CHECK(!shows(SOLIS_ICON_AIRPLANE));
    solis_launcher_open(&settings_app);
    settle();
    /* A page that says what's missing. */
    CHECK(tap_text("Bluetooth"));
    settle();
    CHECK(has_label(lv_screen_active(), "Unavailable"));
    swipe_back();
    settle();
    /* A light appearance, in Settings and at home. */
    const lv_color_t dark_bg =
        lv_obj_get_style_bg_color(lv_screen_active(), 0);
    CHECK(tap_text("Appearance"));
    settle();
    CHECK(tap_text("Light"));
    settle();
    CHECK(solis_settings_light());
    CHECK(lv_obj_get_style_bg_color(lv_screen_active(), 0).red > 200);
    solis_launcher_home();
    run_ms(1500);
    CHECK(lv_obj_get_style_bg_color(lv_screen_active(), 0).red > 200);
    solis_settings_set_light(false);
    run_ms(1500);
    CHECK(lv_color_eq(lv_obj_get_style_bg_color(lv_screen_active(), 0),
                      dark_bg));
    /* Automatic: light from 7:00 to 19:00, until told otherwise. */
    size_t zone_before = solis_settings_time_zone();
    bool hours_before = solis_settings_24_hour();
    solis_settings_set_24_hour(true);
    solis_settings_set_time_zone(0); /* UTC */
    const int64_t midnight = 1798675200; /* 2026-12-31 */
    solis_platform_set_clock(midnight + 12 * 3600);
    CHECK(!solis_settings_light_auto());
    solis_launcher_close_all();
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Appearance"));
    settle();
    CHECK(!has_label(lv_screen_active(), "Light from"));
    CHECK(tap_text("Automatic"));
    settle();
    CHECK(solis_settings_light_auto() && solis_settings_light());
    CHECK(has_label(lv_screen_active(), "Light from") &&
          has_label(lv_screen_active(), "07:00") &&
          has_label(lv_screen_active(), "19:00"));
    CHECK(lv_obj_get_style_bg_color(lv_screen_active(), 0).red > 200);
    /* It changes by itself, on a page that's open... */
    solis_platform_set_clock(midnight + 19 * 3600 - 30);
    run_ms(1500);
    CHECK(solis_settings_light());
    solis_platform_set_clock(midnight + 19 * 3600);
    run_ms(1500);
    CHECK(!solis_settings_light());
    CHECK(lv_color_eq(lv_obj_get_style_bg_color(lv_screen_active(), 0),
                      dark_bg));
    /* ...though not under a wheel being turned. */
    CHECK(tap_text("Dark from"));
    settle();
    lv_obj_t *dark_hour = find_class(lv_screen_active(), &lv_roller_class);
    CHECK(dark_hour && lv_roller_get_selected(dark_hour) == 19);
    lv_roller_set_selected(dark_hour, 20, LV_ANIM_OFF);
    solis_platform_set_clock(midnight + 12 * 3600);
    run_ms(1500);
    CHECK(solis_settings_light());
    CHECK(find_class(lv_screen_active(), &lv_roller_class) == dark_hour);
    CHECK(tap_text("Set"));
    settle();
    CHECK(has_label(lv_screen_active(), "20:00"));
    CHECK(lv_obj_get_style_bg_color(lv_screen_active(), 0).red > 200);
    /* And at home. */
    solis_launcher_home();
    solis_platform_set_clock(midnight + 20 * 3600);
    run_ms(1500);
    CHECK(lv_color_eq(lv_obj_get_style_bg_color(lv_screen_active(), 0),
                      dark_bg));
    /* Without the time, whichever it was stays, after a restart too. */
    solis_platform_set_clock(midnight + 12 * 3600);
    run_ms(1500);
    CHECK(solis_settings_light());
    sim_clock(0, false);
    solis_ui_deinit();
    solis_ui_init();
    run_ms(2500);
    CHECK(solis_settings_light() && solis_settings_light_auto());
    CHECK(solis_settings_light_times().to == 20 * 60);
    solis_launcher_open(&settings_app);
    settle();
    CHECK(has_label(lv_screen_active(), "Automatic"));
    CHECK(tap_text("Appearance"));
    settle();
    CHECK(has_label(lv_screen_active(),
                    "The clock isn't set, so it stays as it is. Set it in "
                    "General, Date & Time, or connect to Wi-Fi."));
    sim_clock(0, true);
    /* By hand again, it stays. */
    solis_platform_set_clock(midnight + 12 * 3600);
    run_ms(1500); /* the note goes */
    CHECK(tap_text("Dark"));
    run_ms(1500);
    CHECK(!solis_settings_light() && !solis_settings_light_auto());
    solis_ui_deinit();
    solis_ui_init();
    run_ms(1500);
    CHECK(!solis_settings_light() && !solis_settings_light_auto());
    solis_settings_set_time_zone(zone_before);
    solis_settings_set_24_hour(hours_before);
    run_ms(SOLIS_UPDATES_KEEP_MS + 1500); /* this start's, checked below */
    solis_launcher_close_all();
    solis_launcher_open(&settings_app);
    settle();
    /* General: storage, and the region's dates. */
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("Storage"));
    settle();
    CHECK(has_label(lv_screen_active(), "1.8 MB of 7.9 MB"));
    CHECK(has_label(lv_screen_active(), "32 MB"));
    swipe_back();
    settle();
    CHECK(tap_text("Language & Region"));
    settle();
    CHECK(tap_text("Dec 31"));
    settle();
    CHECK(solis_settings_month_first());
    solis_settings_set_month_first(false);
    swipe_back();
    settle();
    swipe_back();
    settle();
    /* The action button: nothing at first; then what's chosen, unless the open
     * app uses it. */
    bool was_muted = solis_settings_muted();
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_LONG);
    run_ms(200);
    CHECK(solis_settings_muted() == was_muted);
    CHECK(tap_text("Action Button"));
    settle();
    CHECK(tap_text("Mute"));
    settle();
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_LONG);
    run_ms(200);
    CHECK(solis_settings_muted() != was_muted);
    CHECK(has_label(lv_layer_top(), was_muted ? "Mute off" : "Mute on"));
    run_ms(2000);
    CHECK(!has_label(lv_layer_top(), was_muted ? "Mute off" : "Mute on"));
    CHECK(tap_text("Face"));
    settle();
    solis_launcher_open(&counter_app);
    settle();
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_LONG);
    settle();
    CHECK(solis_launcher_current() == &counter_app);
    solis_launcher_home();
    settle();
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_LONG);
    settle();
    CHECK(solis_launcher_current() == &face_app);
    solis_settings_set_action("none");
    solis_settings_set_muted(was_muted);
    solis_launcher_close_all();
    settle();

    /* Updates. The running version is kept after a while, once each start. */
    int kept = sim_update_kept();
    CHECK(kept > 0);
    run_ms(SOLIS_UPDATES_KEEP_MS * 2);
    CHECK(sim_update_kept() == kept);
    solis_wifi_state_t wifi_now =
        solis_platform_wifi_state(ssid_now, sizeof ssid_now);
    if (wifi_now != SOLIS_WIFI_CONNECTED) {
        solis_settings_set_wifi_enabled(true);
        run_ms(3000);
        solis_settings_wifi_join("Solis Home", "solis1234");
        run_ms(3000);
    }
    CHECK(solis_updates_online());
    solis_screen_set_on(true);
    sim_battery(80, false, false);
    sim_update(NULL, false);
    run_ms(2000);
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("Software Update"));
    settle();
    CHECK(has_label(lv_screen_active(), SOLIS_VERSION));
    CHECK(tap_text("Check for updates"));
    run_ms(600);
    CHECK(has_label(lv_screen_active(), "Checking..."));
    run_ms(2000);
    CHECK(has_label(lv_screen_active(), "Solis is up to date."));
    /* An older release isn't offered; a failed check says so. */
    sim_update("0.3.0", false);
    CHECK(tap_text("Check for updates"));
    run_ms(2500);
    CHECK(has_label(lv_screen_active(), "Solis is up to date."));
    sim_update_fails(true);
    CHECK(tap_text("Check for updates"));
    run_ms(2500);
    CHECK(!solis_updates_available());
    CHECK(has_label(lv_screen_active(),
                    "Couldn't check for updates. Try again later."));
    sim_update_fails(false);
    /* By itself, once a day, and the menus say there's one. */
    sim_update("9.0.0", false);
    int checks = sim_update_checks();
    swipe_back();
    settle();
    run_ms(SOLIS_UPDATES_RETRY_MS + 5000); /* the failed one, again */
    CHECK(sim_update_checks() == checks + 1);
    solis_screen_set_on(true);
    run_ms(1000);
    CHECK(has_label(lv_screen_active(), "9.0.0"));
    swipe_back();
    settle();
    CHECK(has_label(lv_screen_active(), "Update"));
    run_ms(SOLIS_UPDATES_EVERY_MS / 2);
    CHECK(sim_update_checks() == checks + 1);
    run_ms(SOLIS_UPDATES_EVERY_MS / 2 + 5000);
    CHECK(sim_update_checks() == checks + 2);
    solis_updates_set_auto(false);
    run_ms(SOLIS_UPDATES_EVERY_MS + 5000);
    CHECK(sim_update_checks() == checks + 2);
    solis_updates_set_auto(true);
    run_ms(5000);
    solis_screen_set_on(true);
    run_ms(1000);
    /* Not on a low battery, unless it's charging. */
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("Software Update"));
    settle();
    CHECK(has_label(lv_screen_active(), "Pretend news."));
    CHECK(has_label(lv_screen_active(), "Install now"));
    sim_battery(SOLIS_UPDATES_MIN_BATTERY - 1, false, false);
    run_ms(1500);
    solis_battery_alert_close();
    CHECK(!has_label(lv_screen_active(), "Install now"));
    solis_updates_install();
    run_ms(500);
    CHECK(!has_label(lv_screen_active(), "Installing..."));
    sim_battery(80, false, false);
    run_ms(1500);
    /* One that fails can be tried again. */
    sim_update_fails(true);
    CHECK(tap_text("Install now"));
    run_ms(1000);
    CHECK(has_label(lv_screen_active(), "Installing..."));
    run_ms(3000);
    CHECK(sim_restarts() == 0 && has_label(lv_screen_active(), "Install now"));
    sim_update_fails(false);
    /* The screen stays on meanwhile, and it restarts once it's in. */
    solis_settings_set_screen_timeout(15);
    run_ms(9000); /* nearly time for it to turn off */
    CHECK(solis_screen_is_on());
    solis_updates_install(); /* not a tap, which would count as use */
    run_ms(4000);
    CHECK(solis_screen_is_on() && sim_restarts() == 0);
    run_ms(3000);
    CHECK(sim_restarts() == 1);
    solis_settings_set_screen_timeout(SOLIS_SETTINGS_DEFAULT_SCREEN_TIMEOUT);
    /* The Mac's, whatever its version. */
    sim_update("1.1.0-3-gabc1234", true);
    solis_updates_check();
    run_ms(2500);
    CHECK(has_label(lv_screen_active(), "From your Mac"));
    sim_update(NULL, false);
    solis_launcher_close_all();
    settle();
    sim_battery(80, true, true); /* forget how low it has been */
    run_ms(SOLIS_BATTERY_CHARGING_MS + 1500);
    sim_battery(80, false, false);
    run_ms(1500);

    /* The charging screen fades in over what's there, and out. */
    solis_screen_set_on(true);
    run_ms(SOLIS_SCREEN_FADE_IN_MS + 100);
    solis_battery_charging_show(50);
    lv_obj_t *charging = lv_obj_get_child(lv_layer_top(), -1);
    run_ms(100);
    lv_opa_t opa = lv_obj_get_style_opa(charging, 0);
    CHECK(opa > LV_OPA_0 && opa < LV_OPA_COVER);
    run_ms(200);
    CHECK(lv_obj_get_style_opa(charging, 0) == LV_OPA_COVER);
    uint32_t on_top = lv_obj_get_child_count(lv_layer_top());
    solis_battery_charging_close();
    CHECK(!solis_battery_charging_visible());
    run_ms(100);
    opa = lv_obj_get_style_opa(charging, 0);
    CHECK(opa > LV_OPA_0 && opa < LV_OPA_COVER);
    run_ms(300);
    CHECK(lv_obj_get_child_count(lv_layer_top()) == on_top - 1);

    /* Do Not Disturb, by hand: a moon beside the clock... */
    solis_settings_set_screen_timeout(0);
    solis_settings_set_24_hour(true);
    solis_settings_set_time_zone(0); /* UTC */
    solis_platform_set_clock(1798753260); /* 2026-12-31 21:41 UTC */
    sim_battery(80, false, false);
    run_ms(1500);
    CHECK(!shows(SOLIS_ICON_MOON_FILL));
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Do Not Disturb"));
    settle();
    CHECK(!has_label(lv_screen_active(), "From"));
    CHECK(flip_switch("Do Not Disturb", 0));
    CHECK(solis_settings_dnd_now());
    solis_launcher_home();
    run_ms(1500);
    CHECK(shows(SOLIS_ICON_MOON_FILL) && clock_centred());
    /* ...no chime when the cable goes in, so its screen comes at once... */
    int silent = sim_sounds_played();
    sim_battery(80, true, true);
    run_ms(600);
    CHECK(solis_battery_charging_visible());
    run_ms(SOLIS_BATTERY_CHARGING_MS + 500);
    CHECK(sim_sounds_played() == silent);
    /* ...and nothing at all on a dark one. */
    sim_battery(80, false, false);
    run_ms(1500);
    solis_screen_set_on(false);
    run_ms(SOLIS_SCREEN_FADE_OUT_MS + 100);
    sim_battery(80, true, true);
    for (int i = 0; i < 50; i++) {
        run_ms(100);
        CHECK(!sim_screen_on() && !solis_battery_charging_visible());
    }
    CHECK(sim_sounds_played() == silent);
    /* A low battery doesn't light it either: the alert waits there. */
    sim_battery(25, false, false);
    run_ms(1500);
    sim_battery(20, false, false);
    run_ms(1500);
    CHECK(solis_battery_alert_visible() && !sim_screen_on());
    solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
    run_ms(SOLIS_SCREEN_FADE_IN_MS + 100);
    CHECK(sim_screen_on() && solis_battery_alert_visible());
    solis_battery_alert_close();
    /* On a lit one it shows, as ever. */
    sim_battery(10, false, false);
    run_ms(1500);
    CHECK(solis_battery_alert_visible());
    solis_battery_alert_close();
    CHECK(sim_sounds_played() == silent);
    /* A sound the user asks for still plays. */
    solis_launcher_open(&settings_app);
    settle();
    swipe_back();
    settle();
    CHECK(has_label(lv_screen_active(), "On"));
    CHECK(tap_text("Sound"));
    settle();
    CHECK(tap_text("Play test sound"));
    CHECK(sim_sounds_played() == silent + 1);
    /* It's kept, and turns off by hand. */
    solis_ui_deinit();
    solis_ui_init();
    settle();
    CHECK(solis_settings_dnd_now());
    solis_settings_set_dnd(false);
    CHECK(!solis_settings_dnd_now());
    /* Every day: from 22:00 at first, then from 21:30, which is now. */
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Do Not Disturb"));
    settle();
    CHECK(flip_switch("Every day", 0));
    CHECK(has_label(lv_screen_active(), "22:00"));
    CHECK(has_label(lv_screen_active(), "07:00"));
    CHECK(!solis_settings_dnd_now());
    CHECK(tap_text("From"));
    settle();
    lv_obj_t *hour_wheel = find_class(lv_screen_active(), &lv_roller_class);
    CHECK(hour_wheel && lv_roller_get_selected(hour_wheel) == 22);
    lv_roller_set_selected(hour_wheel, 21, LV_ANIM_OFF);
    lv_roller_set_selected(lv_obj_get_sibling(hour_wheel, 1), 30, LV_ANIM_OFF);
    CHECK(tap_text("Set"));
    settle();
    CHECK(has_label(lv_screen_active(), "21:30"));
    CHECK(solis_settings_dnd_now());
    /* Back from a wheel without setting it changes nothing. */
    CHECK(tap_text("To"));
    settle();
    swipe_back();
    settle();
    CHECK(solis_settings_dnd_schedule().to == 7 * 60);
    /* With AM and PM: to 3:30 PM, then back. */
    solis_settings_set_24_hour(false);
    CHECK(tap_text("To"));
    settle();
    hour_wheel = find_class(lv_screen_active(), &lv_roller_class);
    CHECK(hour_wheel && lv_roller_get_selected(hour_wheel) == 7);
    lv_roller_set_selected(hour_wheel, 3, LV_ANIM_OFF);
    lv_roller_set_selected(lv_obj_get_sibling(hour_wheel, 1), 30, LV_ANIM_OFF);
    lv_roller_set_selected(lv_obj_get_sibling(hour_wheel, 2), 1, LV_ANIM_OFF);
    CHECK(tap_text("Set"));
    settle();
    CHECK(has_label(lv_screen_active(), "3:30 PM"));
    CHECK(solis_settings_dnd_schedule().to == 15 * 60 + 30);
    solis_settings_set_24_hour(true);
    solis_settings_set_dnd_schedule((solis_schedule_t){21 * 60 + 30, 7 * 60});
    /* Off by hand for tonight; on again tomorrow. */
    CHECK(flip_switch("Do Not Disturb", 0));
    CHECK(!solis_settings_dnd_now());
    solis_platform_set_clock(1798753260 + 9 * 60 * 60); /* 06:41 */
    CHECK(!solis_settings_dnd_now());
    solis_platform_set_clock(1798753260 + 24 * 60 * 60);
    CHECK(solis_settings_dnd_now());
    /* Kept; and with the clock lost, it does nothing and says why. */
    sim_clock(0, false);
    solis_ui_deinit();
    solis_ui_init();
    settle();
    CHECK(solis_settings_dnd_scheduled() && !solis_settings_dnd_now());
    CHECK(solis_settings_dnd_schedule().from == 21 * 60 + 30);
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("Do Not Disturb"));
    settle();
    CHECK(has_label(lv_screen_active(),
                    "The clock isn't set, so this does nothing yet. Set it in "
                    "General, Date & Time, or connect to Wi-Fi."));
    solis_settings_set_dnd_scheduled(false);
    sim_clock(0, true);
    /* The Action Button switches it. */
    solis_settings_set_action("dnd");
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_LONG);
    run_ms(200);
    CHECK(solis_settings_dnd_now());
    CHECK(has_label(lv_layer_top(), "Do Not Disturb on"));
    solis_ui_button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_LONG);
    run_ms(200);
    CHECK(!solis_settings_dnd_now());
    solis_settings_set_action("none");
    solis_launcher_close_all();
    settle();
    sim_battery(80, true, true); /* forget how low it has been */
    run_ms(SOLIS_BATTERY_CHARGING_MS + 1500);
    sim_battery(80, false, false);
    run_ms(1500);

    /* Transfer or Reset. Each one asks first, and a double tap on its row isn't
     * an answer. */
    solis_settings_set_wifi_enabled(true);
    solis_settings_wifi_join("Solis Home", "solis1234");
    run_ms(3000);
    CHECK(connected_to("Solis Home"));
    int networks_saved = solis_settings_wifi_saved_count();
    CHECK(networks_saved > 1);
    solis_settings_set_screen_timeout(0);
    solis_settings_set_brightness(33, true);
    solis_settings_set_24_hour(false);
    solis_settings_set_light(true);
    solis_settings_set_time_zone_auto(true);
    solis_settings_set_action("mute");
    solis_updates_set_auto(false);
    CHECK(solis_store_set_i32("counter", "taps", 12));
    CHECK(solis_store_set_str(SOLIS_UPDATES_NS, "mac_key", "a key"));
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("Transfer or Reset"));
    settle();
    int restarts = sim_restarts();
    CHECK(tap_text("Restart"));
    CHECK(tap_text("Restart now")); /* too soon */
    CHECK(sim_restarts() == restarts);
    settle();
    CHECK(tap_text("Restart now"));
    CHECK(sim_restarts() == restarts + 1);
    swipe_back();
    settle();
    /* Going back changes nothing. */
    CHECK(tap_text("Reset Settings"));
    settle();
    swipe_back();
    settle();
    CHECK(solis_settings_brightness() == 33);
    /* The settings, but not the networks or the apps' data. */
    uint32_t with_zone = timer_count();
    CHECK(tap_text("Reset Settings"));
    settle();
    run_ms(300);
    CHECK(tap_text("Reset settings"));
    settle();
    CHECK(has_label(lv_screen_active(), "The settings were reset."));
    CHECK(timer_count() == with_zone - 1); /* finding the time zone */
    CHECK(solis_settings_brightness() == SOLIS_SETTINGS_DEFAULT_BRIGHTNESS);
    CHECK(sim_brightness() == SOLIS_SETTINGS_DEFAULT_BRIGHTNESS);
    CHECK(solis_settings_24_hour() && !solis_settings_light());
    CHECK(strcmp(solis_settings_action(), "none") == 0);
    CHECK(strcmp(getenv("TZ"), "UTC0") == 0);
    CHECK(solis_updates_auto());
    CHECK(!solis_store_get_i32(SOLIS_SETTINGS_NS, "h24", &saved));
    CHECK(connected_to("Solis Home") && solis_settings_wifi_enabled());
    CHECK(solis_settings_wifi_saved_count() == networks_saved);
    static uint8_t nets[2048];
    size_t nets_size = sizeof nets;
    CHECK(solis_store_get_blob(SOLIS_SETTINGS_NS, "wifi_nets", nets,
                               &nets_size)); /* not only in memory */
    CHECK(solis_store_get_i32(SOLIS_SETTINGS_NS, "wifi_on", &saved) && saved);
    CHECK(solis_store_get_i32("counter", "taps", &saved) && saved == 12);
    /* Wi-Fi comes back from Airplane Mode, as with its switch. */
    solis_settings_set_airplane(true);
    CHECK(!solis_settings_wifi_enabled());
    CHECK(solis_settings_reset());
    CHECK(!solis_settings_airplane() && solis_settings_wifi_enabled());
    run_ms(3000);
    CHECK(connected_to("Solis Home"));
    solis_settings_set_screen_timeout(0);
    /* Every network: it leaves the one in use, and joins none after it. */
    CHECK(tap_text("Forget All Networks"));
    settle();
    run_ms(300);
    CHECK(tap_text("Forget networks"));
    run_ms(SOLIS_WIFI_RETRY_MIN_MS * 2);
    CHECK(has_label(lv_screen_active(), "The networks were forgotten."));
    CHECK(solis_settings_wifi_saved_count() == 0);
    CHECK(solis_settings_wifi_enabled() && !connected_to("Solis Home"));
    solis_ui_deinit();
    solis_ui_init();
    settle();
    CHECK(solis_settings_wifi_saved_count() == 0);
    /* Everything, the Mac's key too, and then it restarts. */
    solis_settings_set_brightness(33, true);
    solis_launcher_open(&settings_app);
    settle();
    CHECK(tap_text("General"));
    settle();
    CHECK(tap_text("Transfer or Reset"));
    settle();
    CHECK(tap_text("Erase Everything"));
    settle();
    run_ms(300);
    restarts = sim_restarts();
    CHECK(tap_text("Erase everything"));
    CHECK(sim_restarts() == restarts + 1);
    char erased[32];
    CHECK(!solis_store_get_str(SOLIS_UPDATES_NS, "mac_key", erased,
                               sizeof erased));
    CHECK(!solis_store_get_i32("counter", "taps", &saved));
    CHECK(!solis_store_get_i32(SOLIS_SETTINGS_NS, "brightness", &saved));
    solis_ui_deinit();
    solis_ui_init();
    settle();
    CHECK(solis_settings_brightness() == SOLIS_SETTINGS_DEFAULT_BRIGHTNESS);
    CHECK(!solis_settings_wifi_enabled());

    /* Torn down with one of these showing. */
    sim_battery(15, false, false);
    run_ms(1500);
    CHECK(solis_battery_alert_visible());
    solis_ui_deinit();
    run_ms(100);
    CHECK(!solis_battery_alert_visible() && !solis_power_off_visible());
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);

    puts("ok");
    return 0;
}
