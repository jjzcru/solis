# Architecture

One UI, written once in C against LVGL, runs in four hosts. The UI never touches hardware or the OS directly: everything it needs from outside comes through the **platform seam**.

```
                ┌──────────────────────────────────────────────┐
                │ ui/            launcher + apps (C, LVGL 9.5) │
                │                knows nothing about hardware  │
                └───────────────┬──────────────────────────────┘
                                │ solis_platform.h, solis_store.h, solis_log.h
       ┌────────────────────────┼─────────────────────┬──────────────────────┐
       ▼                        ▼                     ▼                      ▼
 firmware/                simulator/            simulator/              simulator/
 ESP32-S3 board           solis_sim             solis_sim_hot           test_ui
 BSP display + touch,     SDL window, mouse,    SDL window, ui/ loaded  fake display and
 sensors, NVS, buttons    keyboard stand-ins    as a library, reloaded  touch, no window
                                                on every rebuild
```

The rule that keeps this working: **nothing in `ui/` includes ESP-IDF, SDL or OS headers.** If the UI needs something new from the outside world, it becomes a function in the seam with one implementation per host.

## The platform seam

| Function | Board (`firmware/main/`) | Simulator (`simulator/`) |
| --- | --- | --- |
| `solis_platform_name()` | `"ESP32-S3"` | `"simulator"` |
| `solis_platform_status()` | Local time (invalid until something sets the clock); battery level, charging and USB power from the AXP2101, read at most every 2 s; Wi-Fi signal bars from the joined network (hidden when Wi-Fi is off) | The Mac's clock; a battery that starts at 80%, with the **C** key plugging the charger in and out (tests call `sim_battery`); full Wi-Fi |
| `solis_platform_clock()` | Seconds since 1970, once SNTP or the user has set the clock | The Mac's clock (tests move it with `sim_clock`) |
| `solis_platform_version()` | `esp_app_get_description()->version` (`git describe` at build time) | `git describe` when CMake configured |
| `solis_platform_network()` | The station's MAC, and its IPv4 and IPv6 addresses from `esp_netif` | Made-up addresses |
| `solis_platform_set_brightness()` | `bsp_display_brightness_set` (the panel's own brightness) | A black layer over the window |
| `solis_platform_set_screen_on()` | The panel's brightness to 0 and back (the BSP keeps the panel handle private, so no panel sleep yet); off, a slower processor and Wi-Fi that listens less often. See [Battery and Power](Battery-and-Power.md#with-the-screen-off) | Nothing: the UI draws the black itself |
| `solis_platform_power_off()` | The AXP2101 turns every supply off | Closes the window (tests check `sim_powered_off`) |
| `solis_platform_set_time_zone()` | `setenv("TZ")` + `tzset()` | The same |
| `solis_platform_set_time_auto()`, `_set_clock()` | SNTP started or stopped (`wifi.c`); `settimeofday` | Remembered for the tests (`sim_time_auto`); an offset from the Mac's clock |
| `solis_platform_time_zone_find()`, `_found()` | One HTTPS request to ipinfo.io on its own task (`zone.c`); the UI polls for the outcome. See [Date and Time](Date-and-Time.md) | The Mac's own time zone after a second, with no request (tests choose it with `sim_time_zone`) |
| `solis_platform_wifi_*()` | ESP-IDF Wi-Fi as a station; events update state under a lock and the UI polls it, so no Wi-Fi callback runs on the UI's task. Once joined, SNTP sets the clock | Four pretend networks: "Solis Home" (password `solis1234`), "Cafe Libre" (open), two that refuse every password; scans and joins take about a second |
| `solis_platform_portal_*()` | The setup hotspot (`firmware/main/portal.c`): AP+STA, a WPA2 network named after the watch + the end of its MAC (`solis_name_ssid`) with a random password, DHCP option 114, a DNS server that answers every name with the watch (`dns_server.c`, from ESP-IDF's captive portal example), and `esp_http_server` | The same page on `http://localhost:8080`, served from the settings timer (no thread); tests call `sim_portal_request` |
| `solis_platform_sound_available()`, `_set_volume()`, `_play()` | The ES8311 codec through the BSP; a sound task opens the codec per sound, so the amplifier is off between sounds | The Mac's speakers through SDL (tests count sounds instead) |
| `solis_platform_storage()` | The running image's length, `nvs_get_stats` and the flash chip's size | Made-up sizes |
| `solis_platform_memory()` | `heap_caps_get_free_size` / `_total_size` | `false`: the Mac's memory says nothing about the board's |
| `solis_platform_motion()` | The QMI8658 accelerometer and gyroscope, in screen axes. See [Motion and Buttons](Motion-and-Buttons.md) | A pretend watch tilted and spun with the keyboard |
| `solis_platform_restart()` | `esp_restart` | The program starts itself again (tests count them, `sim_restarts`) |
| `solis_store_*()` | NVS (`store.c`). See [Storage](Storage.md) | A table saved to `<build>/solis-store.txt` (`store.c`) |
| `solis_log()` | Passed to `ESP_LOGx`. See [Logging](Logging.md) | Printed in the same format to stderr |

The other direction, from host to UI, is `solis_ui.h`: `solis_ui_init()`, `solis_ui_deinit()` and `solis_ui_button()`.

The linker picks the implementation: the firmware links `firmware/main/`, the simulator builds link `simulator/platform.c` and `store.c`. There's no runtime switching, so the board pays nothing for the abstraction.

**The simulator's own seam** is `simulator/sim_host.h`: the keyboard and the speakers, the only things `platform.c` needs from the computer. `host_sdl.c` provides them through SDL for the simulators with a window; `host_headless.c` has neither, for the tests. Only `main.c`, `hot_reload.h` and `host_sdl.c` know about SDL, and `-DSOLIS_SIM_WINDOW=OFF` leaves them out.

**Adding a capability** means: declare it in the seam, implement it in `firmware/main/` (a driver) and in `simulator/` (a stand-in, ideally one tests can control, see `simulator/sim_platform.h`), then use it from `ui/`.

## Builds

There are two build systems: ESP-IDF for the board, plain CMake for the Mac. `ui/CMakeLists.txt` serves both:

```cmake
if(ESP_PLATFORM)        # inside ESP-IDF
    idf_component_register(SRCS ${SOLIS_UI_SRCS} ...)
else()                  # anywhere else
    add_library(solis_ui STATIC ...)        # linked into solis_sim and the tests
    add_library(solis_ui_hot MODULE ...)    # loaded by solis_sim_hot
endif()
```

`SOLIS_UI_SRCS` at the top of that file is the one list of UI source files. Every build also compiles the generated icon fonts (see [Icons](Icons.md)).

| Output | Built by | Contains | Used for |
| --- | --- | --- | --- |
| `firmware/build/solis.bin` | `tools/dev/fw.sh build` (`idf.py build`) | ESP-IDF, FreeRTOS, the BSP, LVGL, `ui/` as a component, `firmware/main/` | Flashing the board |
| `build/simulator/solis_sim` | `tools/dev/sim.sh build` (CMake at the root) | LVGL + SDL, `ui/`, the simulator's platform | Running the UI in a window |
| `build/simulator/solis_sim_hot` + `…/ui/libsolis_ui_hot.so` | same | The executable holds LVGL, SDL and the platform; the library only `ui/` | [Hot Reload](Hot-Reload.md) |
| `build/simulator/test_ui`, `test_face`, `test_store`, `test_update`, `test_rtc`, `test_networks`, `test_schedule`, `test_name`, `test_dnd` | same | See [Testing](Testing.md) | `ctest` |

The root `CMakeLists.txt` only does `add_subdirectory(simulator)`, which does `add_subdirectory(../ui ui)`. `simulator/` is also a complete CMake project on its own (`cd simulator && cmake -B build`). The firmware reaches `ui/` through `EXTRA_COMPONENT_DIRS "../ui"`, and gets LVGL from `ui/idf_component.yml` (9.5.0, the same tag the simulator fetches).

## Startup

**On the board** (`firmware/main/main.c`):

1. ESP-IDF boots, sets up PSRAM and FreeRTOS, and calls `app_main`.
2. `store_init()` mounts NVS, before the UI, because apps load their saved state when they open.
3. `bsp_display_start()` brings up the CO5300 panel and CST9217 touch controller, and starts the task that runs LVGL.
4. With the display lock held, `solis_ui_init()` applies the saved settings (brightness, time zone) and starts the launcher.
5. `buttons_init()` (BOOT) and `motion_init()` (the QMI8658, including measuring the gyroscope's offset). `app_main` returns; from then on everything happens in the LVGL task.

**In the simulator** (`simulator/main.c`): opens the store file, creates an SDL window and a mouse input device, starts the UI, draws the round bezel on LVGL's system layer, applies `--app` and `--recents`, then loops on `lv_timer_handler()` and the B key. Everything is on one thread.

## Threading

LVGL isn't thread-safe, so: **only the LVGL task touches LVGL objects.**

That task has 12 KB of stack (`UI_STACK` in `firmware/main/main.c`), of which about 5 KB were left after a tour of Settings and the apps. Large local arrays in `ui/` go `static` or in `lv_malloc`: running out crashes the board, and the simulator can't show it.

- Everything in `ui/` runs inside LVGL (event callbacks and `lv_timer`s), so it never takes a lock.
- On the board, `bsp_display_lock()` / `bsp_display_unlock()` guard LVGL for code outside it.
- **Driver callbacks hand events over instead of handling them in place.** A button, a sensor interrupt or a network event takes the lock only to call `lv_async_call(fn, data)`, and `fn` runs later in the LVGL task. Doing UI work in the callback's own task isn't just a race: it runs on that task's stack. The `esp_timer` task has 3.5 KB, and a BOOT press that rendered the home transition there once overflowed it.
- The simulator has one thread, so these bugs only show up on the board.

## See also

- [Project Structure](Project-Structure.md): every directory and file.
- [Launcher](Launcher.md) and [Apps](Apps.md): the UI side.
- [Board and Firmware](Board-and-Firmware.md): the hardware side.
