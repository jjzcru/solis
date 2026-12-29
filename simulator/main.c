#include <stdio.h>
#include <string.h>

#include <SDL2/SDL.h>

#include "solis_ui.h"

/* Covers the corners that the round panel does not have. */
static void add_round_bezel(void)
{
    const int32_t border = SOLIS_SCREEN_SIZE / 4;
    lv_obj_t *bezel = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(bezel);
    lv_obj_remove_flag(bezel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(bezel, SOLIS_SCREEN_SIZE + 2 * border, SOLIS_SCREEN_SIZE + 2 * border);
    lv_obj_set_style_radius(bezel, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(bezel, border, 0);
    lv_obj_set_style_border_color(bezel, lv_color_hex(0x303030), 0);
    lv_obj_set_style_border_opa(bezel, LV_OPA_COVER, 0);
    lv_obj_center(bezel);
}

static int save_screenshot(const char *path)
{
    lv_draw_buf_t *shot = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
    if (!shot) {
        return 1;
    }
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(
        shot->data, shot->header.w, shot->header.h, 16, shot->header.stride, SDL_PIXELFORMAT_RGB565);
    int failed = !surface || SDL_SaveBMP(surface, path) != 0;
    if (failed) {
        fprintf(stderr, "screenshot: %s\n", SDL_GetError());
    }
    SDL_FreeSurface(surface);
    lv_draw_buf_destroy(shot);
    return failed;
}

int main(int argc, char **argv)
{
    lv_init();
    lv_display_t *display = lv_sdl_window_create(SOLIS_SCREEN_SIZE, SOLIS_SCREEN_SIZE);
    lv_sdl_window_set_title(display, "solis");
    lv_sdl_mouse_create();

    solis_ui_init();
    add_round_bezel();

    if (argc == 3 && strcmp(argv[1], "--screenshot") == 0) {
        return save_screenshot(argv[2]);
    }

    /* Closing the window exits the process (LV_SDL_DIRECT_EXIT). */
    while (1) {
        uint32_t wait_ms = lv_timer_handler();
        SDL_Delay(LV_CLAMP(1, wait_ms, 10));
    }
}
