# Testing

```sh
tools/dev/sim.sh test      # or: ctest --test-dir build --output-on-failure
```

Nine test programs, in `simulator/`. They need no window, so they run on a Mac or on Linux:

| Test | Covers |
| --- | --- |
| `test_ui` | The real UI against a fake display and touchscreen: every navigation path and gesture, apps keeping state in the background, closing from every place, BOOT presses and their fallbacks, Counter saving to the store and Face reading it (with the mood by parity), opening and closing every registered app without leaking screens or timers, the screen fading off and on, the battery's history, alert, charging screen and Low Power Mode, powering off, and tearing the UI down mid-transition and starting it again |
| `test_face` | The Face model (`face_model.c`) without drawing: springs, tilt, flings, dizziness, surprise, blink rate, moods |
| `test_store` | The store and its file: types, missing keys, name limits, small buffers, erase, namespaces, reloading from the file (including strings with tabs and newlines) |
| `test_update` | The description of an [update](Updates.md): what's refused, and which version is newer |
| `test_schedule` | A part of every day (`solis_schedule.c`), across midnight too |
| `test_dnd` | When Do Not Disturb is on: by hand, by its schedule, turned off for a night, without a clock |
| `test_rtc` | The clock chip's date conversion (`rtc_time.c`): every day from 2000 to 2099, and refusing a time the chip lost or that isn't a date |
| `test_networks` | The list of saved Wi-Fi networks, and loading the one solis 1.2.0 stored |
| `test_name` | What the watch's name may be, the setup hotspot's name (32 bytes, its ending always whole), and the text of its QR code |

## Which kind of test

| To test | Write |
| --- | --- |
| A screen, an app or a Settings page, as a user sees it | A block in `test_ui.c` ([below](#adding-a-test-for-an-app)) |
| Rules or calculations that don't draw | A suite of its own, like `test_face.c` |
| Firmware code | Move what doesn't touch the hardware to its own file, as `rtc_time.c` is to `clock_chip.c`, and give that a suite |
| A chip, the radio, sleep | The board, by hand |

## Creating a suite

A suite is a small C program that returns 0 if everything passed. `simulator/test_face.c` is one to copy.

1. Create `simulator/test_<name>.c`, with the `CHECK` macro from `test_face.c`, a function per behaviour that returns 0, and a `main` that runs them:

   ```c
   static int test_springs(void)
   {
       solis_spring_t s = solis_spring(0, 14, 0.45f);
       s.target = 1;
       for (int i = 0; i < 480; i++) {
           solis_spring_step(&s, 1.0f / 240);
       }
       CHECK(solis_spring_at_rest(&s));
       return 0;
   }
   ```

2. Add it to the end of `simulator/CMakeLists.txt`:

   ```cmake
   add_executable(test_face test_face.c)
   target_link_libraries(test_face PRIVATE solis_ui) # all of ui/
   add_test(NAME face COMMAND test_face)
   ```

   For a firmware file, list it instead of linking `solis_ui`: `add_executable(test_rtc test_rtc.c ../firmware/main/rtc_time.c)`.

3. Run them all with `tools/dev/sim.sh test`, or only yours, from `simulator/`: `ctest --test-dir build -R face --output-on-failure`.
4. Break the code on purpose and watch it fail.

GitHub runs whatever `add_test` lists, so a new suite needs nothing there.

## How `test_ui` works

It runs LVGL with a flush that does nothing and a touchscreen it controls, and advances time by hand (`run_ms`). It acts like a user, by position and by visible text:

- `tap(x, y)`, `tap_text("Counter")` (scrolls the item into view first), `drag(from, dx, dy, hold_ms)`
- `swipe_home()`, `swipe_recents()`, `swipe_back()`, `swipe_card_up(name)`
- `solis_ui_button(...)` for the BOOT button, `sim_motion_override(...)` for motion

It finds controls by what a user sees, not by internals, except for Counter's buttons, found by position so they can be renamed freely.

## Adding a test for an app

`test_ui` already opens and closes every app in `solis_apps[]` and checks that it leaves no screens or timers behind, so a new app gets that for free. For what the app does:

1. In `simulator/test_ui.c`, declare it with the others at the top: `extern const solis_app_t hello_app;`.
2. Add a block to `main()`, before `solis_ui_deinit()`, at a point where every app is closed:

```c
    /* Counter keeps its count after being closed. */
    solis_launcher_open(&counter_app);
    settle(); /* let the opening animation finish */
    CHECK(tap_text("Reset"));
    CHECK(tap_text("Tap me"));
    CHECK(has_label(lv_screen_active(), "Taps: 1"));
    solis_launcher_close_all();
    settle();
    solis_launcher_open(&counter_app);
    settle();
    CHECK(has_label(lv_screen_active(), "Taps: 1"));
    solis_launcher_close_all(); /* leave home as you found it */
    settle();
```

3. Run `tools/dev/sim.sh test`. A failure prints the line and the condition.
4. Break the app on purpose and watch the test fail (below).

Time only passes in `run_ms()` and what calls it (`settle()`, taps, drags), so waiting an hour takes moments: `run_ms(60 * 60 * 1000)`.

If an app has rules of its own (a game, a timer, the Face's moods), keep them in a separate file that doesn't draw, as `face_model.c` does, and test that directly, as `test_face.c` does. See [Creating a suite](#creating-a-suite).

## AddressSanitizer

Most C memory errors only show up as odd behaviour on the board. Run the tests with AddressSanitizer and UndefinedBehaviorSanitizer on the Mac before flashing anything that adds C code:

```sh
cd simulator
cmake -G Ninja -B build-asan -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer" \
      -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-asan && ctest --test-dir build-asan --output-on-failure
```

On Linux, add `ASAN_OPTIONS=detect_stack_use_after_return=0` before the tests, or `test_ui` takes about 10 minutes. Linux also reports memory that was never freed, which the Mac doesn't.

## Checking that a test can fail

When adding a test for a bug or a feature, break the code on purpose once and watch the test fail: remove the save in `pause`, the `lv_timer_delete` in a `destroy`, or put the old structure back. Several tests here were checked that way, and a few checks turned out to need fixing.

## On GitHub

The **Tests** workflow (`.github/workflows/tests.yml`) runs on every pull request, and on every push to `main` and `develop`: the simulator's tests, the same tests with the sanitizers, and the firmware build. All of it runs on Linux.

The simulator's jobs turn off its window, which leaves only the tests and needs no SDL. To build the same way:

```sh
cmake -G Ninja -B build-tests -DSOLIS_SIM_WINDOW=OFF
cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
```

So GitHub doesn't compile the window itself (`main.c`, `host_sdl.c`, `hot_reload.h`): after changing those, run `tools/dev/sim.sh build` on the Mac.

## What only the board shows

Speed, memory pressure, real colours, touch feel, power and sleep, timing with other tasks, and anything about the sensors and buttons. For those, the firmware logs (see [Logging](Logging.md)); for a one-off check, a temporary probe in `app_main` that logs a result, removed afterwards.
