# Architecture

How solis is put together: what each directory is for, how the same UI code runs on the board, in a Mac window and under tests, how the launcher manages apps, and how hot reload swaps code into a running simulator.

## The big picture

One UI, written once in C against LVGL, runs in four hosts. The UI never touches hardware or the OS directly; everything it needs from outside comes through one header, `ui/include/solis_platform.h`.

```
                ┌──────────────────────────────────────────────┐
                │ ui/            launcher + apps (C, LVGL 9.5) │
                │                knows nothing about hardware  │
                └───────────────┬──────────────────────────────┘
                                │ solis_platform.h  (time, battery, Wi-Fi, memory…)
       ┌────────────────────────┼─────────────────────┬──────────────────────┐
       ▼                        ▼                     ▼                      ▼
 firmware/                simulator/            simulator/              simulator/
 ESP32-S3 board           solis_sim             solis_sim_hot           test_ui
 BSP display + touch      SDL window, mouse     SDL window, ui/ loaded  fake display and
 real clock, heap         stand-in values       as a library, reloaded  touch, no window
                                                on every rebuild
```

The rule that keeps this working: **nothing in `ui/` includes ESP-IDF, SDL or OS headers.** If the UI needs something new from the outside world, it becomes a function in `solis_platform.h` with one implementation per host.

## Repository layout

```
solis/
├── CMakeLists.txt            host build from the root: the simulator and its tests
├── ui/                       the shared UI, built three ways (see "Builds")
│   ├── CMakeLists.txt
│   ├── include/
│   │   ├── solis_platform.h  the seam: what the UI needs from the host
│   │   ├── solis_ui.h        solis_ui_init / solis_ui_deinit, screen size
│   │   ├── solis_launcher.h  the launcher's public API
│   │   └── solis_app.h       the app interface (solis_app_t) and the registry
│   ├── solis_ui.c            entry points; starts and stops the launcher
│   ├── launcher/
│   │   ├── launcher.c        running apps, which view is showing, transitions
│   │   ├── launcher_home.c   status bar and pages of app icons
│   │   ├── launcher_recents.c  cards for running apps
│   │   ├── launcher_gesture.c  edge swipes on the top layer
│   │   └── launcher_internal.h  shared between those files only
│   └── apps/
│       ├── apps.c            the registry: which apps exist, in launcher order
│       ├── face/face.c       draws the face
│       ├── face/face_model.c the face's behaviour: springs driven by motion
│       ├── counter/counter.c
│       └── about/about.c
├── simulator/                Mac host
│   ├── CMakeLists.txt        solis_sim, solis_sim_hot, test_ui
│   ├── main.c                SDL window, command-line options, main loop
│   ├── hot_reload.h          loading and reloading ui/ as a library
│   ├── platform.c            solis_platform.h with stand-in values (keyboard as motion)
│   ├── store.c               solis_store.h in a file
│   ├── sim_platform.h        lets tests set the stand-ins
│   ├── test_ui.c             drives the UI with a fake touchscreen
│   ├── test_face.c           the face model's behaviour, without drawing
│   ├── test_store.c          the key-value store, including its file
│   └── lv_conf.h             LVGL configuration for the Mac
├── firmware/                 ESP-IDF project for the board
│   ├── CMakeLists.txt        adds ../ui as a component
│   ├── main/main.c           app_main and solis_platform.h for the board
│   ├── main/store.c          solis_store.h on NVS
│   ├── main/idf_component.yml  the Waveshare BSP dependency
│   ├── sdkconfig.defaults    chip, flash, PSRAM, LVGL options
│   └── partitions.csv
├── tools/
│   └── icons/                generates the icon fonts from Phosphor (Node.js)
│       ├── generate.mjs      scans ui/, writes solis_icons.h and one font per size
│       ├── icons.cmake       hooks the generator into both builds
│       ├── package.json      Phosphor and lv_font_conv, pinned by package-lock.json
│       └── LICENSE-phosphor
├── docs/                     this
└── .vscode/                  shared tasks, debug configs, IntelliSense
```

## The platform seam

`ui/include/solis_platform.h` declares everything the UI asks of its host:

| Function | Board (`firmware/main/main.c`) | Simulator (`simulator/platform.c`) |
| --- | --- | --- |
| `solis_platform_name()` | `"ESP32-S3"` | `"simulator"` |
| `solis_platform_status()` | Local time from the system clock (invalid until something sets it), battery and Wi-Fi hidden until there are drivers | The Mac's clock, 80% battery, full Wi-Fi |
| `solis_platform_memory()` | `heap_caps_get_free_size` / `_total_size` | `false`: the Mac's memory says nothing about the board's |
| `solis_log()` (`solis_log.h`, used through `SOLIS_LOGI` and friends) | Formats the message and passes it to `ESP_LOGx`, so it gets ESP-IDF's format, colours and level filtering, out of the USB-C port | Prints the same format and colours to stderr |
| `solis_store_*()` (`solis_store.h`) | NVS, in `firmware/main/store.c` | A table saved to `<build>/solis-store.txt` after every change, in `simulator/store.c`; tests keep it in memory (`sim_store_open`) |
| `solis_platform_motion()` | The QMI8658 (accelerometer and gyroscope) through Waveshare's `qmi8658` driver, rotated into screen axes | A pretend watch tilted and spun with the keyboard; tests can set the readings with `sim_motion_override` (`simulator/sim_platform.h`) |

The linker picks the implementation: the firmware links `main.c`, the simulator builds link `platform.c`. There's no runtime switching and no function-pointer table, so the board pays nothing for the abstraction.

Adding a capability (say, the accelerometer) means: declare it in `solis_platform.h`, implement it in `firmware/main/` (a driver) and in `simulator/platform.c` (a stand-in, ideally controllable so tests and you can fake a shake), then use it from `ui/`.

## Builds

There are two build systems, because the board's toolchain is ESP-IDF and the Mac's is plain CMake. `ui/CMakeLists.txt` serves both:

```cmake
if(ESP_PLATFORM)        # inside ESP-IDF
    idf_component_register(SRCS ${SOLIS_UI_SRCS} ...)
else()                  # anywhere else
    add_library(solis_ui STATIC ...)        # linked into solis_sim and test_ui
    add_library(solis_ui_hot MODULE ...)    # loaded by solis_sim_hot
endif()
```

`SOLIS_UI_SRCS` at the top of that file is the single list of UI source files; every build uses it. Every build also compiles the generated icon fonts (next section).

| Output | Built by | Contains | Used for |
| --- | --- | --- | --- |
| `firmware/build/solis.bin` | `idf.py build` in `firmware/` | ESP-IDF, FreeRTOS, the BSP, LVGL, `ui/` as a component, `main.c` | Flashing the board |
| `build/simulator/solis_sim` | `cmake --build build` (root) | LVGL + SDL, `ui/` linked in, `main.c`, `platform.c` | Running the UI in a window |
| `build/simulator/solis_sim_hot` + `build/simulator/ui/libsolis_ui_hot.so` | same | The executable holds LVGL, SDL and the platform; the library holds only `ui/` | Hot reload |
| `build/simulator/test_ui` | same | `ui/` linked in, `platform.c`, a fake display and touchscreen | `ctest` |

The root `CMakeLists.txt` only does `add_subdirectory(simulator)`, which in turn does `add_subdirectory(../ui ui)`. `simulator/` is also a complete CMake project on its own (`cd simulator && cmake -B build`), which is what `simulator/build/` and `simulator/build-asan/` are.

The firmware reaches `ui/` through `EXTRA_COMPONENT_DIRS "../ui"` in `firmware/CMakeLists.txt`, and LVGL comes from `ui/idf_component.yml` (version 9.5.0, the same tag the simulator fetches).

## Icons

Icons are [Phosphor](https://phosphoricons.com) glyphs, drawn as text with generated LVGL fonts. Code refers to them by name, `SOLIS_ICON_<NAME>` or `SOLIS_ICON_<NAME>_FILL`, which are UTF-8 strings defined in the generated `solis_icons.h` (included by `solis_app.h`). Fonts exist per size: `solis_icons_16`, `_24`, `_32`, `_48`.

Only what's used is built, at two levels:

1. **Icons.** On every build, `tools/icons/generate.mjs` scans the `.c` and `.h` files under `ui/` (comments stripped) for `SOLIS_ICON_…` names, and runs LVGL's `lv_font_conv` to make each size's font with just those glyphs, plus `QUESTION` as a stand-in. `solis_icons.h` declares all 3,024 names, so any icon compiles; only the used ones cost flash.
2. **Sizes.** Each size is its own `.c` file. On the Mac, an object nothing references isn't pulled from the static library; on the board, ESP-IDF links with `--gc-sections`. Either way, a size no code uses doesn't reach the binary.

How it's wired (`tools/icons/icons.cmake`):

- A custom command produces `solis_icons.stamp`, with the header and fonts as byproducts, into `<build>/…/ui/icons/`. It depends on every file under `ui/`, on a list of those files (so adding or deleting a file counts), and on the generator.
- The generator rewrites a file only when its content changes, so an edit that doesn't change which icons are used recompiles nothing, and when nothing changed at all it costs about 0.2 s.
- Regular and fill share codepoints in Phosphor, so fill glyphs are remapped to the same codepoint + `0x100000` (Supplementary Private Use Area-B). One font holds both weights.
- In ESP-IDF, the setup is skipped during the requirements pass (`CMAKE_BUILD_EARLY_EXPANSION`), where custom commands aren't allowed.

Glyphs are 4 bits per pixel. Measured on the board build: the 14 icons used today take 17 KB of flash across all four sizes (9 KB of it at 48 px).

## Startup

**On the board** (`firmware/main/main.c`):

1. ESP-IDF boots, sets up PSRAM and FreeRTOS, and calls `app_main`.
2. `bsp_display_start()` brings up the CO5300 panel and the CST9217 touch controller, and starts a FreeRTOS task that runs LVGL.
3. `app_main` takes the display lock, calls `solis_ui_init()`, releases the lock, sets the brightness and returns. From then on everything happens in the LVGL task.

**In the simulator** (`simulator/main.c`): creates an SDL window and a mouse input device, calls the UI's init, draws the round bezel on LVGL's system layer, applies `--app`/`--recents`, then runs `lv_timer_handler()` in a loop. Everything is on one thread.

## Threading

LVGL isn't thread-safe, so the rule is: **only the LVGL task touches LVGL objects.**

- On the board, `bsp_display_lock()` / `bsp_display_unlock()` guard LVGL. Any other task (Wi-Fi, sensors, later) must hold the lock, or better, send a message that the UI handles in an `lv_timer`.
- Everything in `ui/` already runs inside LVGL (event callbacks and `lv_timer`s), so it never takes the lock itself.
- **Hand events over; don't handle them in place.** A driver callback (a button, a sensor interrupt, a network event) should take the lock only to call `lv_async_call(fn, data)`, and let `fn` run in the LVGL task. Doing UI work directly in the callback's task is not just a race: it runs on that task's stack, and the `esp_timer` task has 3.5 KB. Going home from the BOOT button did that once, rendering a snapshot there, and overflowed it.
- In the simulator there's only one thread, so the question doesn't arise; that's also why bugs of this kind only show up on the board.

## The launcher

The launcher (`ui/launcher/`) is modelled on ESP-Brookesia's Phone system with its default dark stylesheet, adapted to a round 466 × 466 screen.

### Views

At any moment one of three views is showing: `HOME`, `APP` (one app on screen) or `RECENTS`.

| From | Action | To |
| --- | --- | --- |
| HOME | Tap an icon | APP |
| HOME | Swipe up from the bottom and hold (if any app is running) | RECENTS |
| APP | Quick swipe up from the bottom, or back | HOME (the app keeps running) |
| APP | Swipe up from the bottom and hold | RECENTS |
| RECENTS | Tap a card | APP |
| RECENTS | Quick swipe up, back, or closing the last app | HOME |

`launcher.c` owns the state: `view`, the home screen, the recents screen (when showing) and the list of running apps. `launcher_home.c`, `launcher_recents.c` and `launcher_gesture.c` only build UI and call back into the public API (`solis_launcher_open`, `_home`, `_recents`, `_back`, `_close`).

### Running apps

Running apps are kept in `tasks[]`, most recently used first, at most `SOLIS_LAUNCHER_MAX_RUNNING` (4). Each entry holds the app, its screen, and a snapshot of that screen for the recents card.

| Event | What happens |
| --- | --- |
| Open an app that isn't running | If 4 are running, the least recently used is closed. A new black screen is created, `app->create(screen)` builds the UI, and the entry goes to the front |
| Open an app that's running | Its entry moves to the front, `app->resume()` is called, and its existing screen is shown again |
| Leave an app (home or recents) | Its screen is snapshotted (`lv_snapshot_take`, 466 × 466 RGB565 = 434 KB) and `app->pause()` is called. The screen is kept |
| Close an app | `app->destroy()` is called, its screen and snapshot are freed |

### Who deletes which screen

Getting this wrong crashes LVGL, so it's worth spelling out:

| Screen | Created | Deleted |
| --- | --- | --- |
| Home | Once, by `solis_launcher_start` | Only by `solis_launcher_stop` |
| An app's screen | When the app opens | When the app closes. If it's on screen at the time, the transition to home deletes it when the animation ends |
| Recents | Each time recents opens | By the transition that leaves it |

Transitions use `lv_screen_load_anim` with a 200 ms fade. Its last argument says whether to delete the screen being left; it's `true` only when leaving recents or closing the visible app. While a transition is running, the launcher ignores new navigation requests.

### Gestures

`launcher_gesture.c` puts two invisible, clickable areas on LVGL's top layer, so they sit above every screen:

| Area | Gesture | Action |
| --- | --- | --- |
| Bottom edge, 240 × 40 px | Swipe up ≥ 50 px, released within 800 ms | Home |
| Bottom edge | Swipe up ≥ 50 px and hold ≥ 800 ms | Recents (fires without waiting for release) |
| Left edge, 28 × 240 px (in apps and recents only) | Swipe right ≥ 50 px | Back: `app->back()` first, home if it returns false |

A white bar at the bottom grows with the upward swipe and shrinks back when released, like Brookesia's gesture indicator. The thresholds are Brookesia's defaults.

### Home and recents

- **Home**: a status bar (Wi-Fi, clock, battery from `solis_platform_status`, refreshed by a 1 s `lv_timer`) over a horizontally scrolling row of pages. Each page is a 2 × 2 grid of 140 px cells with 98 px icons; dots at the bottom show the page.
- **Recents**: free memory at the top (if the platform reports it), a scrolling row of round cards showing each app's snapshot, and a trash button. Swiping a card up closes that app; when the last app closes, recents goes home.

## Apps

An app is one `solis_app_t` (see `ui/include/solis_app.h`): an id, a name, an icon (`LV_SYMBOL_*`), a colour, `create`, and optional `destroy`, `pause`, `resume` and `back`. Each app file exports exactly that struct and keeps everything else `static`. `ui/apps/apps.c` lists them in the order the launcher shows.

```
create ──▶ [running] ──pause──▶ [background] ──resume──▶ [running]
                 └──────────────── destroy (closed) ◀──────────┘
```

The contract:

- `create` gets an empty black screen and builds into it. The bottom ~40 px and left ~28 px belong to the gestures.
- `destroy` undoes everything LVGL won't undo by deleting the screen: `lv_timer`s, animations on objects outside the screen, `malloc`ed memory. Forgetting this is the most likely bug, and the tests check for it.
- An app never calls another app. Apps that need to react to each other (a round timer feeding a pet, later) should do it through events, not direct calls.

Step-by-step instructions for adding an app are in the [README](../README.md#adding-an-app).

## Motion and the Face app

**Axes.** `solis_platform_motion` reports in screen axes: x right, y down, z out of the screen. Acceleration is in g and includes gravity (face up reads `az = +1`; tilting the right edge down makes `ax` negative). Rotation is in degrees per second, right-handed. On the board, the QMI8658 sits rotated, so `firmware/main/main.c` maps sensor −Y to screen x, −X to y and −Z to z, the same mapping Waveshare's `04_Immersive_block` example uses, and logs one reading at boot to check it.

**Springs.** `ui/include/solis_spring.h` is a damped spring, header only. `solis_spring_step_all` splits a frame into steps of at most 1/240 s and caps a late frame at 0.1 s, so stiff springs stay stable.

**The face** (`ui/apps/face/`) is split in two:

- `face_model.c` is pure C. Each feature is a spring with its own character: pupils are lively (frequency 14, damping 0.45), lids fast and firm (45, 1.0), mood slow and smooth (5, 0.9), dizziness slower still (3, 1.0), the poke wobble jelly-like (16, 0.3). The inputs only set targets: tilt sets where the pupils go (downhill), the gyroscope adds to their velocity (flinging them along a turn), a spin over 150 °/s sets dizzy (pupils orbit), a jolt more than 0.7 g from 1 g sets surprised (wide eyes, small pupils, an "o" mouth), a timer blinks, and a tap cycles happy, neutral, sad.
- `face.c` draws the pose with plain LVGL shapes (no vector engine): white eyes that clip their contents, pupils, black lids sliding and tilting over them, a round lower lid for smiling eyes, and an `lv_line` mouth bent into a parabola. A 16 ms timer steps the model, and objects are only touched when their pixels change, so a resting face costs no redraws. The timer stops while the app is in the background.

## Storage

`solis_store.h` is a key-value store: integers, strings and blobs, in namespaces. Like the platform functions, it has one implementation per host.

- **Sharing.** Each app writes under its own namespace, its id, and anyone can read anything. Counter saves `counter/taps`; Face reads it and shows it. `SOLIS_STORE_SHARED` (`"shared"`) is for values no single app owns. Writes aren't restricted by code, only by this convention.
- **When to save.** On `pause` and `destroy`, not on every change: flash wears with writes, and pausing is exactly when another app may start reading. Counter does this. Something that must never be lost, such as a purchase or a setting, can save immediately.
- **Board.** NVS in the `nvs` partition (24 KB, room for several hundred small values), mounted by `store_init()` in `app_main` before the UI starts, because apps load their state in `create`. NVS spreads writes to even out wear, and a write either completes or doesn't happen. If the partition is full or from a newer format, it's erased rather than left unusable.
- **Simulator.** An in-memory table written to `<build>/solis-store.txt` (through a temporary file and a rename) after every change. Both `solis_sim` and `solis_sim_hot` use it, and it survives hot reloads because it's host code. It follows NVS's rules: names up to 15 characters, one type per key.
- **Larger data**, such as history or logs, belongs in a filesystem partition (LittleFS) or a time-series store (FlashDB), not NVS. Neither exists yet.

## Hardware buttons

The **BOOT** button (GPIO0) reaches the UI as `solis_ui_button(SOLIS_BUTTON_BOOT, press)`, where `press` is a click, a double click or a long press. A click is reported 180 ms after release if no second press follows, so a click and a double click never both happen; a long press is reported after 1.5 s, while still held.

- **On the board**, `firmware/main/main.c` registers GPIO0 with Espressif's `button` component, which debounces and classifies presses. Its callbacks run in the `esp_timer` task, so `main.c` only queues the press with `lv_async_call`, and LVGL delivers it from its own task (see "Threading").
- **In the simulator**, the B key goes through the same rules, in `simulator/main.c`.
- **In the UI**, the launcher offers the press to the open app's `button` hook first. If the app doesn't take it, a click goes home and a double click opens recents.

The **PWR** button isn't wired up: it's connected to the AXP2101 power chip, not a GPIO, so it needs a driver for that chip first. Holding it is also how the chip powers the board off.

## Memory (board)

| Setting | Why |
| --- | --- |
| 8 MB octal PSRAM enabled (`CONFIG_SPIRAM`) | Room for screens of background apps and snapshots |
| `CONFIG_LV_USE_CLIB_MALLOC=y` | LVGL allocates with `malloc` instead of a fixed 64 KB pool. Blocks of 16 KB or more go to PSRAM automatically (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`) |
| `CONFIG_LV_USE_SNAPSHOT=y` | Recents cards. If a snapshot can't be allocated, the card shows the app's icon instead |
| Montserrat 14, 16, 28, 48 | The only text fonts compiled in; the simulator's `lv_conf.h` enables the same set. Icons use their own generated fonts |

`firmware/sdkconfig` is generated from `sdkconfig.defaults` and isn't committed. After changing the defaults, delete `firmware/sdkconfig` so the next build picks them up.

## Hot reload

`solis_sim_hot` (with `simulator/hot_reload.h`) swaps new UI code into a running simulator.

**The split.** The UI is built a second time as `libsolis_ui_hot.so`, a loadable module that contains only `ui/`. It's compiled with LVGL's headers but not linked against LVGL; its references to LVGL and to `solis_platform_*` stay unresolved (`-undefined dynamic_lookup` on macOS). `solis_sim_hot` links all of LVGL (`WHOLE_ARCHIVE`, since the UI may use parts the executable doesn't) and exports it. So there is exactly one copy of LVGL, the display and the input device, and they live in the part that's never reloaded.

**The calls.** `simulator/main.c` calls the UI only through a small table (`ui_api_t`: init, deinit, open, recents, current, the app list). The normal build fills it with the linked-in functions; the hot build fills it with `dlsym` from the loaded library.

**A reload**, triggered when the library file changes and has stopped changing for one 250 ms poll:

1. Copy the new library to a unique file name and `dlopen` it. (The linker rewrites the file in place, and `dlopen` caches by path, so each build gets its own copy.) If loading fails, keep running the current build.
2. Remember the open app's id, as a string: the app's struct lives in the old library.
3. Call the old `solis_ui_deinit()`. It shows a blank screen (which also completes any transition in progress), closes every app through `destroy`, and deletes the home screen, the recents screen, the gesture areas and the status timer.
4. Check that no LVGL timer still points into the old library. If one does, an app's `destroy` missed it: the old library stays in memory instead of crashing, with a warning.
5. `dlclose` the old library and delete its copy.
6. Call the new `solis_ui_init()` and reopen the remembered app.

**Limits.** State in the apps' own `static` variables resets on every reload, because it lives in the library. Changes to `simulator/` (the window, `platform.c`, `hot_reload.h`) aren't reloaded: restart. The test in `test_ui.c` covers step 3 by tearing the UI down mid-transition and starting it again, and checking that nothing is left behind.

**Driving it.** The VS Code task **Simulator: watch** runs `solis_sim_hot` and `watchexec`, which rebuilds only `solis_ui_hot` when a `.c`, `.h` or `.txt` file in `ui/` changes. Stopping the task closes the window; closing the window stops the task.

## Tests

`simulator/test_ui.c` runs the real UI against a fake display (a flush that does nothing) and a fake touchscreen, with time advanced by hand. It acts like a user, by coordinates and by visible text:

- `tap(x, y)`, `tap_text("Counter")` (scrolls the item into view first), `drag(from, dx, dy, hold_ms)`.
- `swipe_home()`, `swipe_recents()`, `swipe_back()`, `swipe_card_up(name)`.

It checks every navigation path, that apps keep state in the background, that closing works from every place, that opening and closing every registered app leaks no screens or timers, and that the UI can be torn down and restarted. Run it with `ctest --test-dir build`.

For memory errors, build with AddressSanitizer:

```sh
cd simulator
cmake -G Ninja -B build-asan -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
      -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-asan && ./build-asan/test_ui
```

## Tooling and workflow

- **VS Code** (`.vscode/`): tasks for building, running, hot-reloading and testing the simulator and for building and flashing the firmware; debug configs for the simulator and the tests (the C/C++ extension's lldb); IntelliSense switching between the simulator's and the firmware's `compile_commands.json`. Every task forces zsh, so it works whatever your terminal's shell is.
- **Git**: git-flow. `main` is what's released, `develop` is where work lands, and features go on `feature/<name>` branches started from `develop`.

## Where things go

| You want to… | Change |
| --- | --- |
| Add an app | `ui/apps/<id>/<id>.c`, `ui/CMakeLists.txt` (`SOLIS_UI_SRCS`), `ui/apps/apps.c` |
| Give the UI access to hardware or the OS | `ui/include/solis_platform.h`, `firmware/main/` (real), `simulator/platform.c` (stand-in) |
| Animate something physically | `solis_spring_t` from `ui/include/solis_spring.h`; see the Face app |
| Change how navigation works | `ui/launcher/launcher.c` (state), `launcher_gesture.c` (input) |
| Change how home or recents look | `ui/launcher/launcher_home.c`, `launcher_recents.c` |
| Use an icon | `SOLIS_ICON_<NAME>` with a `solis_icons_<size>` font; nothing else to register |
| Add an icon size | `SOLIS_ICON_SIZES` in `ui/CMakeLists.txt` |
| Change an LVGL option or font | `firmware/sdkconfig.defaults` **and** `simulator/lv_conf.h`, kept in step |
| Change the LVGL version | `ui/idf_component.yml` **and** the tag in `simulator/CMakeLists.txt` |
