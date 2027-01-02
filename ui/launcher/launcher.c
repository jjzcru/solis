/* The launcher's core: which apps are running, and which screen is showing. */
#include <string.h>

#include "launcher_internal.h"
#include "solis_action.h"

#define TRANSITION_MS 200

typedef enum { VIEW_HOME, VIEW_APP, VIEW_RECENTS } view_t;

static view_t view;
static lv_obj_t *home_screen;
static lv_obj_t *recents_screen;
static launcher_task_t tasks[SOLIS_LAUNCHER_MAX_RUNNING];
static size_t task_count;
static lv_timer_t *status_timer;

size_t launcher_task_count(void)
{
    return task_count;
}

const launcher_task_t *launcher_task(size_t index)
{
    return index < task_count ? &tasks[index] : NULL;
}

lv_obj_t *launcher_screen_create(uint32_t bg_color, uint32_t text_color)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(bg_color), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(text_color), 0);
    lv_obj_set_style_text_font(screen, &lv_font_montserrat_28, 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    return screen;
}

static bool transitioning(void)
{
    return lv_display_get_screen_loading(NULL) != NULL;
}

static int find_task(const solis_app_t *app)
{
    for (size_t i = 0; i < task_count; i++) {
        if (tasks[i].app == app) {
            return (int)i;
        }
    }
    return -1;
}

static void move_to_front(size_t index)
{
    launcher_task_t task = tasks[index];
    memmove(&tasks[1], &tasks[0], index * sizeof tasks[0]);
    tasks[0] = task;
}

/* Swaps in `screen`. If `delete_old`, the screen being left is deleted when the
 * animation ends; otherwise it's kept (home, and apps in the background). */
static void show(lv_obj_t *screen, bool delete_old)
{
    lv_indev_t *indev = lv_indev_active();
    if (indev) {
        /* The release that ends this gesture must not click the new screen. */
        lv_indev_wait_release(indev);
    }
    lv_screen_load_anim(screen, LV_SCREEN_LOAD_ANIM_FADE_IN, TRANSITION_MS, 0,
                        delete_old);
}

/* The app on screen goes to the background: snapshot it for recents, pause it. */
static void send_foreground_to_background(void)
{
    launcher_task_t *task = &tasks[0];
    if (task->snapshot) {
        lv_draw_buf_destroy(task->snapshot);
    }
    task->snapshot = lv_snapshot_take(
        task->screen, LV_COLOR_FORMAT_RGB565); /* NULL if out of memory */
    if (task->app->pause) {
        task->app->pause();
    }
}

/* Leaving recents deletes it; leaving an app keeps it running. */
static bool leave_current_view(void)
{
    if (view == VIEW_APP) {
        send_foreground_to_background();
    }
    bool delete_old = view == VIEW_RECENTS;
    if (delete_old) {
        recents_screen = NULL;
    }
    return delete_old;
}

static void remove_task(size_t index, bool delete_screen)
{
    launcher_task_t task = tasks[index];
    memmove(&tasks[index], &tasks[index + 1],
            (task_count - index - 1) * sizeof tasks[0]);
    task_count--;

    if (task.app->destroy) {
        task.app->destroy();
    }
    if (delete_screen) {
        lv_obj_delete(task.screen);
    }
    if (task.snapshot) {
        lv_draw_buf_destroy(task.snapshot);
    }
}

static void refresh_status(lv_timer_t *t)
{
    (void)t;
    solis_settings_refresh_light();
    launcher_home_refresh_status();
}

void solis_launcher_start(void)
{
    view = VIEW_HOME;
    task_count = 0;
    recents_screen = NULL;
    home_screen = launcher_home_create();
    lv_screen_load_anim(home_screen, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, true);
    launcher_gesture_create();
    launcher_gesture_set_back_enabled(false);
    status_timer = lv_timer_create(refresh_status, 1000, NULL);
}

void solis_launcher_stop(void)
{
    /* Switch to a plain screen first. This also completes any screen transition in progress. */
    lv_obj_t *blank = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(blank, lv_color_black(), 0);
    lv_screen_load(blank);
    lv_indev_reset(NULL, NULL);

    while (task_count > 0) {
        remove_task(task_count - 1, true);
    }
    if (recents_screen) {
        lv_obj_delete(recents_screen);
        recents_screen = NULL;
    }
    lv_obj_delete(home_screen);
    home_screen = NULL;
    launcher_gesture_delete();
    lv_timer_delete(status_timer);
    status_timer = NULL;
    view = VIEW_HOME;
}

void solis_launcher_open(const solis_app_t *app)
{
    if (app == NULL || transitioning() ||
        (view == VIEW_APP && tasks[0].app == app)) {
        return;
    }
    bool delete_old = leave_current_view();

    int index = find_task(app);
    if (index >= 0) {
        move_to_front((size_t)index);
        if (app->resume) {
            app->resume();
        }
    } else {
        if (task_count == SOLIS_LAUNCHER_MAX_RUNNING) {
            remove_task(task_count - 1,
                        true); /* least recently used; never on screen */
        }
        memmove(&tasks[1], &tasks[0], task_count * sizeof tasks[0]);
        task_count++;
        tasks[0] = (launcher_task_t){
            .app = app, .screen = launcher_screen_create(0x000000, 0xFFFFFF)};
        app->create(tasks[0].screen);
    }

    view = VIEW_APP;
    launcher_gesture_set_back_enabled(true);
    show(tasks[0].screen, delete_old);
}

void solis_launcher_home(void)
{
    if (view == VIEW_HOME || transitioning()) {
        return;
    }
    bool delete_old = leave_current_view();
    view = VIEW_HOME;
    launcher_gesture_set_back_enabled(false);
    launcher_home_refresh_status();
    show(home_screen, delete_old);
}

void solis_launcher_recents(void)
{
    if (view == VIEW_RECENTS || task_count == 0 || transitioning()) {
        return;
    }
    leave_current_view();
    view = VIEW_RECENTS;
    launcher_gesture_set_back_enabled(true);
    recents_screen = launcher_recents_create();
    show(recents_screen, false);
}

void solis_launcher_back(void)
{
    if (view == VIEW_APP && tasks[0].app->back && tasks[0].app->back()) {
        return;
    }
    solis_launcher_home();
}

void solis_launcher_button(solis_button_t button, solis_press_t press)
{
    if (transitioning()) {
        return;
    }
    if (view == VIEW_APP && tasks[0].app->button &&
        tasks[0].app->button(button, press)) {
        return;
    }
    if (press == SOLIS_PRESS_CLICK) {
        solis_launcher_home();
    } else if (press == SOLIS_PRESS_DOUBLE) {
        solis_launcher_recents();
    } else if (press == SOLIS_PRESS_LONG) {
        solis_action_run();
    }
}

void solis_launcher_close(const solis_app_t *app)
{
    int index = find_task(app);
    if (index < 0) {
        return;
    }
    if (view == VIEW_APP && index == 0) {
        /* Closing the app on screen: go home, and let the transition delete its screen. */
        if (transitioning()) {
            return;
        }
        view = VIEW_HOME;
        launcher_gesture_set_back_enabled(false);
        show(home_screen, true);
        remove_task(0, false);
        return;
    }
    remove_task((size_t)index, true);
}

void solis_launcher_close_all(void)
{
    while (task_count > 0) {
        size_t before = task_count;
        solis_launcher_close(tasks[task_count - 1].app);
        if (task_count == before) {
            return; /* mid-transition; try again later */
        }
    }
}

const solis_app_t *solis_launcher_current(void)
{
    return view == VIEW_APP ? tasks[0].app : NULL;
}

bool solis_launcher_is_running(const solis_app_t *app)
{
    return find_task(app) >= 0;
}

bool solis_launcher_recents_visible(void)
{
    return view == VIEW_RECENTS;
}
