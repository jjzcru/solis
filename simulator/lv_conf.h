#ifndef LV_CONF_H
#define LV_CONF_H

/* Anything not set here uses LVGL's default. */
#define LV_COLOR_DEPTH 16 /* same as the panel */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_LOG 1
#define LV_LOG_PRINTF 1

#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_24 1 /* the home clock */
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_48 1

#ifdef SOLIS_SIM_WINDOW /* the CMake option: off builds only the tests */
#define LV_USE_SDL 1
#define LV_SDL_INCLUDE_PATH <SDL2/SDL.h>
#endif
#define LV_USE_SNAPSHOT 1
#define LV_USE_QRCODE 1

#endif
