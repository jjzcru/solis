# solis

A tiny app launcher and apps for the [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C), built with ESP-IDF and LVGL.

It has a launcher modelled on [ESP-Brookesia](https://github.com/espressif/esp-brookesia)'s Phone system, adapted to the round screen, and two starter apps: Counter and About.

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

## Simulator

```sh
brew install cmake ninja sdl2
cd simulator
cmake -G Ninja -B build
cmake --build build && ./build/solis_sim
```

The mouse acts as touch. Run the tests with `ctest --test-dir build`. Start in an app with `./build/solis_sim --app counter` (repeat `--app` to have several running, add `--recents` to open recents), and save the screen with `--screenshot out.bmp`.

## VS Code

Open the repository root. VS Code offers the C/C++ and CMake Tools extensions (`.vscode/extensions.json`), and CMake Tools builds the root `CMakeLists.txt`, which is the simulator and its tests, into `build/`. The first configure downloads LVGL and takes a while.

- **Build:** `Cmd+Shift+B`.
- **Run or debug the simulator:** F5 in Run and Debug (`Simulator`, `Simulator: open app…` or `UI tests`). Breakpoints in `ui/` work.
- **Tasks** (`Tasks: Run Task`): run the simulator, run it on every save (needs `brew install watchexec`), run the tests, and build or flash the firmware. The firmware tasks expect ESP-IDF in `~/esp/esp-idf` and pick the first `/dev/cu.usbmodem*` port.
- **IntelliSense:** pick `Simulator` or `Firmware` with `C/C++: Select a Configuration`; each reads its build's `compile_commands.json`.

The config assumes an Apple Silicon Mac with Homebrew in `/opt/homebrew`.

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
       .icon = LV_SYMBOL_HOME,  /* any LV_SYMBOL_* */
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

The test in `simulator/test_ui.c` opens, backgrounds and closes every app repeatedly, and fails if a screen or timer is left behind.