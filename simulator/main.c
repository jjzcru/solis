#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <SDL2/SDL.h>

#include "sim_platform.h"
#include "solis_launcher.h"
#include "solis_ui.h"

/*
 * Everything this file calls in ui/. The normal build points these straight at
 * the linked-in code. The hot-reload build (SOLIS_HOT) loads ui/ as a library
 * instead and fills them in from it, again after every rebuild.
 */
typedef struct {
    void (*init)(void);
    void (*deinit)(void);
    void (*open)(const solis_app_t *app);
    void (*recents)(void);
    void (*button)(solis_button_t button, solis_press_t press);
    const solis_app_t *(*current)(void);
    const solis_app_t *const *apps;
    const size_t *app_count;
} ui_api_t;

static ui_api_t ui;

#ifdef SOLIS_HOT
#include "hot_reload.h"
#else
static bool ui_load(void)
{
    ui = (ui_api_t){
        .init = solis_ui_init,
        .deinit = solis_ui_deinit,
        .open = solis_launcher_open,
        .recents = solis_launcher_recents,
        .button = solis_ui_button,
        .current = solis_launcher_current,
        .apps = solis_apps,
        .app_count = &solis_app_count,
    };
    return true;
}
#endif

/* Covers the corners that the round panel does not have. It's on the system
 * layer, above everything the UI draws, including its own top-layer objects. */
static void add_round_bezel(void)
{
    const int32_t border = SOLIS_SCREEN_SIZE / 4;
    lv_obj_t *bezel = lv_obj_create(lv_layer_sys());
    lv_obj_remove_style_all(bezel);
    lv_obj_remove_flag(bezel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(bezel, SOLIS_SCREEN_SIZE + 2 * border,
                    SOLIS_SCREEN_SIZE + 2 * border);
    lv_obj_set_style_radius(bezel, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(bezel, border, 0);
    lv_obj_set_style_border_color(bezel, lv_color_hex(0x303030), 0);
    lv_obj_set_style_border_opa(bezel, LV_OPA_COVER, 0);
    lv_obj_center(bezel);
}

static int save_screenshot(const char *path)
{
    lv_draw_buf_t *shot =
        lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
    if (!shot) {
        return 1;
    }
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(
        shot->data, shot->header.w, shot->header.h, 16, shot->header.stride,
        SDL_PIXELFORMAT_RGB565);
    int failed = !surface || SDL_SaveBMP(surface, path) != 0;
    if (failed) {
        fprintf(stderr, "screenshot: %s\n", SDL_GetError());
    }
    SDL_FreeSurface(surface);
    lv_draw_buf_destroy(shot);
    return failed;
}

static const solis_app_t *find_app(const char *id)
{
    for (size_t i = 0; i < *ui.app_count; i++) {
        if (strcmp(ui.apps[i]->id, id) == 0) {
            return ui.apps[i];
        }
    }
    return NULL;
}

/* The B key stands in for the BOOT button, with the same rules as the board's
 * button component: a click is reported 180 ms after release if no second press
 * follows, two presses make a double click, and holding 1.5 s is a long press. */
static void poll_boot_key(void)
{
    static bool down, long_sent;
    static uint32_t down_at, released_at;
    static int clicks;

    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    bool pressed = keys[SDL_SCANCODE_B];
    uint32_t now = SDL_GetTicks();

    if (pressed && !down) {
        down = true;
        down_at = now;
        long_sent = false;
    } else if (pressed && !long_sent && now - down_at >= 1500) {
        long_sent = true;
        clicks = 0;
        ui.button(SOLIS_BUTTON_BOOT, SOLIS_PRESS_LONG);
    } else if (!pressed && down) {
        down = false;
        if (!long_sent) {
            clicks++;
            released_at = now;
        }
    }
    if (!down && clicks > 0 && now - released_at > 180) {
        if (clicks <= 2) {
            ui.button(SOLIS_BUTTON_BOOT,
                      clicks == 1 ? SOLIS_PRESS_CLICK : SOLIS_PRESS_DOUBLE);
        }
        clicks = 0;
    }
}

/* The P key stands in for the power button (PWR): a press shorter than 1.5 s
 * is a click when released, as the AXP2101 reports it; held that long, it's a
 * long press. (On the board, holding PWR longer still powers it off.) */
static void poll_power_key(void)
{
    static bool down, long_sent;
    static uint32_t down_at;
    bool pressed = SDL_GetKeyboardState(NULL)[SDL_SCANCODE_P];
    if (pressed && !down) {
        down = true;
        down_at = SDL_GetTicks();
        long_sent = false;
    } else if (pressed && !long_sent && SDL_GetTicks() - down_at >= 1500) {
        long_sent = true;
        ui.button(SOLIS_BUTTON_PWR, SOLIS_PRESS_LONG);
    } else if (!pressed && down) {
        down = false;
        if (!long_sent) {
            ui.button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK);
        }
    }
}

/* Runs LVGL for a while, so a screen transition can finish. */
static void run_for(uint32_t ms)
{
    uint32_t end = SDL_GetTicks() + ms;
    while (SDL_GetTicks() < end) {
        lv_timer_handler();
        SDL_Delay(5);
    }
}

static int usage(void)
{
    fputs("usage: solis_sim [--app <id>]... [--recents] [--screenshot "
          "<file.bmp>]\napps:",
          stderr);
    for (size_t i = 0; i < *ui.app_count; i++) {
        fprintf(stderr, " %s", ui.apps[i]->id);
    }
    fputc('\n', stderr);
    return 2;
}

int main(int argc, char **argv)
{
    sim_store_open(SOLIS_SIM_STORE);

    if (!ui_load()) {
        return 1;
    }

    const char *app_ids[SOLIS_LAUNCHER_MAX_RUNNING];
    int app_count = 0;
    bool recents = false;
    const char *screenshot = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--app") == 0 && i + 1 < argc &&
            app_count < SOLIS_LAUNCHER_MAX_RUNNING) {
            app_ids[app_count] = argv[++i];
            if (!find_app(app_ids[app_count++])) {
                return usage();
            }
        } else if (strcmp(argv[i], "--recents") == 0) {
            recents = true;
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            screenshot = argv[++i];
        } else {
            return usage();
        }
    }

    lv_init();
    lv_display_t *display =
        lv_sdl_window_create(SOLIS_SCREEN_SIZE, SOLIS_SCREEN_SIZE);
    lv_sdl_window_set_title(display, "solis");
    lv_sdl_mouse_create();

    ui.init();
    add_round_bezel();
    for (int i = 0; i < app_count; i++) {
        ui.open(find_app(app_ids[i]));
        run_for(400);
    }
    if (recents) {
        ui.recents();
        run_for(400);
    }

    if (screenshot) {
        return save_screenshot(screenshot);
    }

    /* Closing the window exits the process (LV_SDL_DIRECT_EXIT). */
    while (1) {
#ifdef SOLIS_HOT
        hot_reload_poll();
#endif
        poll_boot_key();
        poll_power_key();
        sim_battery_poll();
        if (sim_powered_off()) {
            return 0;
        }
        if (sim_restarts()) {
            SDL_Quit();
            execv(argv[0], argv);
            perror("restart");
            return 1;
        }
        uint32_t wait_ms = lv_timer_handler();
        SDL_Delay(LV_CLAMP(1, wait_ms, 10));
    }
}
