# solis

A tiny app launcher and apps for the [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C), built with ESP-IDF and LVGL.

It has a launcher modelled on [ESP-Brookesia](https://github.com/espressif/esp-brookesia)'s Phone system, adapted to the round screen, and three apps: Face (eyes that follow the motion sensor), Counter and About.

- **Home:** a status bar (Wi-Fi, clock, battery) over pages of app icons, 2 × 2 per page; swipe left and right between pages.
- **Apps keep running** in the background when you leave them, up to four at a time.
- **Gestures:** swipe up from the bottom edge to go home; swipe up and hold to see recent apps; swipe right from the left edge to go back.
- **Recents:** a card per running app with a snapshot of its screen. Tap to open, swipe a card up to close it, or tap the trash button to close all.

## Layout

- `ui/`: the launcher and apps, shared by both builds. Hardware is reached only through `solis_platform.h`.
  - `ui/launcher/`: the launcher. `launcher.c` tracks running apps and switches screens; `launcher_home.c`, `launcher_recents.c` and `launcher_gesture.c` are the home screen, the recents screen and the edge gestures.
  - `ui/apps/`: one folder per app, plus `apps.c`, the registry.
- `simulator/`: runs `ui/` in a window on the Mac.
- `firmware/`: ESP-IDF project that runs `ui/` on the board.
- `docs/`: how it fits together. Start with [docs/architecture.md](docs/architecture.md).

## Simulator

```sh
brew install cmake ninja sdl2 node
cd simulator
cmake -G Ninja -B build
cmake --build build && ./build/solis_sim
```

The mouse acts as touch, and the keyboard stands in for the motion sensor (click the window first): the **arrow keys** tilt the watch, **Q**/**E** spin it, and **space** knocks it. **B** is the BOOT button. Run the tests with `ctest --test-dir build`. Start in an app with `./build/solis_sim --app counter` (repeat `--app` to have several running, add `--recents` to open recents), and save the screen with `--screenshot out.bmp`.

### Hot reload

`solis_sim_hot` keeps the window open and swaps in the new UI whenever `ui/` is rebuilt, reopening the app you were in:

```sh
brew install watchexec
cmake -G Ninja -B build && cmake --build build      # from the repository root
./build/simulator/solis_sim_hot --app counter &
watchexec -e c,h,txt -w ui -- cmake --build build --target solis_ui_hot
```

State held in the apps' own variables (the tap count) resets on each reload, and changes to `simulator/` need a restart. In VS Code, the **Simulator: watch** tasks do all of this. See [docs/architecture.md](docs/architecture.md#hot-reload) for how it works.

## VS Code

Open the repository root. VS Code offers the C/C++ and CMake Tools extensions (`.vscode/extensions.json`), and CMake Tools builds the root `CMakeLists.txt`, which is the simulator and its tests, into `build/`. The first configure downloads LVGL and takes a while.

- **Build:** `Cmd+Shift+B`.
- **Run or debug the simulator:** F5 in Run and Debug (`Simulator`, `Simulator: open app…` or `UI tests`). Breakpoints in `ui/` work.
- **Tasks** (`Tasks: Run Task`): run the simulator, run it with hot reload on every save (needs `brew install watchexec`), run the tests, and build or flash the firmware. Every task runs under zsh whatever your terminal's shell is. The firmware tasks expect ESP-IDF in `~/esp/esp-idf` and pick the first `/dev/cu.usbmodem*` port.
- **IntelliSense:** pick `Simulator` or `Firmware` with `C/C++: Select a Configuration`; each reads its build's `compile_commands.json`.

The config assumes an Apple Silicon Mac with Homebrew in `/opt/homebrew`.

## Icons

Icons come from [Phosphor](https://phosphoricons.com) (MIT): all 1,512, in regular and fill weights. Use them by name:

```c
lv_obj_t *icon = lv_label_create(parent);
lv_obj_set_style_text_font(icon, &solis_icons_32, 0);   /* sizes: 16, 24, 32, 48 */
lv_label_set_text(icon, SOLIS_ICON_TIMER);              /* or SOLIS_ICON_TIMER_FILL */
```

The name is the icon's name on phosphoricons.com in capitals, with `-` as `_`: `hand-tap` is `SOLIS_ICON_HAND_TAP`. For an app's launcher icon, set `.icon = SOLIS_ICON_…`.

Only icons that the code uses are built in. On every build, `tools/icons/generate.mjs` scans `ui/` for `SOLIS_ICON_…` names (outside comments) and generates one LVGL font per size containing just those; the linker then drops any size nothing uses. Stop using an icon and it's gone from the next build. This needs Node.js; the first configure installs the pinned npm packages into `tools/icons/node_modules`. To add a size, add it to `SOLIS_ICON_SIZES` in `ui/CMakeLists.txt`.

## Logging

Any code in `ui/` can log with `ui/include/solis_log.h`:

```c
#include "solis_log.h"

SOLIS_LOGI("counter", "tap: %d", (int)taps);   /* also SOLIS_LOGE, SOLIS_LOGW, SOLIS_LOGD */
```

prints `I (12345) counter: tap: 7`: the level, milliseconds since start, the tag and the message. On the board it goes through ESP-IDF's logging, out of the USB-C port; watch it with `idf.py -p /dev/cu.usbmodem1101 monitor` or the **Firmware: monitor** task (close the monitor before flashing). In the simulator it prints to the terminal running it. Debug lines (`SOLIS_LOGD`) are hidden on the board unless the log level is raised in `menuconfig`. Log events, not every frame: a log line costs about a millisecond on the board.

## Saving data

`ui/include/solis_store.h` is a key-value store that survives closing an app and rebooting. Each app writes under its own namespace, named after its id, and any app can read any namespace:

```c
#include "solis_store.h"

/* Counter, when it goes to the background or closes: */
solis_store_set_i32("counter", "taps", taps);

/* Counter, when it opens; or any other app (Face shows it): */
int32_t taps;
if (!solis_store_get_i32("counter", "taps", &taps)) {
    taps = 0;  /* never saved */
}
```

There are integers, strings and blobs (small structs: put a version number in them), and `solis_store_erase`. Names are at most 15 characters, and a key keeps the type it was first saved with. Flash wears with writes, so save when something meaningful happens, such as an app pausing or closing, not on every tap. On the board the store is NVS, ESP-IDF's key-value store in flash; in the simulator it's `build/solis-store.txt`, which you can read, edit or delete.

## Animating with springs

`ui/include/solis_spring.h` is a damped spring: a value that chases a target and settles, with a little overshoot or none. Animating with springs instead of fixed durations is what makes motion feel physical. Changing the target mid-flight just bends the motion, and kicking the velocity makes it wobble.

```c
solis_spring_t pupil = solis_spring(0, 14, 0.45f);  /* start, frequency (rad/s), damping */
pupil.target = tilt;                                /* every frame: set where it should go */
solis_spring_step(&pupil, dt);                      /* ...and step it */
lv_obj_set_x(obj, (int32_t)(pupil.value * 40));
```

Frequency is how quickly it responds (about 6 is slow, 20 snappy); damping 1 settles without overshoot, lower bounces. The Face app (`ui/apps/face/`) is the worked example: its behaviour is plain C in `face_model.c`, tested in `simulator/test_face.c`, and `face.c` only draws it.

## Adding an app

1. Create `ui/apps/<id>/<id>.c`. It exports one `const solis_app_t <id>_app` and keeps everything else `static`:

   ```c
   #include "solis_app.h"

   static void create(lv_obj_t *screen)
   {
       lv_obj_t *label = lv_label_create(screen);
       lv_label_set_text(label, "Hello");
       lv_obj_center(label);
   }

   const solis_app_t hello_app = {
       .id = "hello",
       .name = "Hello",
       .icon = SOLIS_ICON_HOUSE,  /* any Phosphor icon, see "Icons" */
       .color = 0x30D158,
       .create = create,
   };
   ```

2. Add the file to `SOLIS_UI_SRCS` in `ui/CMakeLists.txt`.
3. Declare it with `extern` in `ui/apps/apps.c` and add it to `solis_apps[]`, in the order the launcher should show.

`create` gets a black, non-scrollable screen. Keep the bottom ~40 px and the left ~28 px free of controls: those edges are for the navigation gestures.

The lifecycle follows Brookesia's: going home sends an app to the background, where its screen and state are kept, until it's closed from recents (or the launcher needs room: at most `SOLIS_LAUNCHER_MAX_RUNNING` apps run at once). The optional hooks:

| Hook | Called when | Use it to |
| --- | --- | --- |
| `destroy` | The app is closed | Delete anything LVGL won't delete with the screen: `lv_timer`s, animations on other objects, `malloc`ed memory. See `ui/apps/about/about.c` |
| `pause` / `resume` | The app goes to the background / comes back | Stop work nobody can see, such as fast timers or sensors |
| `back` | The back gesture | Return `true` if the app handled it (closing a sub-page); otherwise the launcher goes home |
| `button` | A hardware button: `SOLIS_BUTTON_BOOT` with `SOLIS_PRESS_CLICK`, `_DOUBLE` or `_LONG` | Return `true` if the app used it; otherwise a click goes home and a double click opens recents. See `ui/apps/counter/counter.c` |

The test in `simulator/test_ui.c` opens, backgrounds and closes every app repeatedly, and fails if a screen or timer is left behind.