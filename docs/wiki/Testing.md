# Testing

```sh
tools/dev/sim.sh test      # or: ctest --test-dir build --output-on-failure
```

Three test programs, in `simulator/`, all on the Mac:

| Test | Covers |
| --- | --- |
| `test_ui` | The real UI against a fake display and touchscreen: every navigation path and gesture, apps keeping state in the background, closing from every place, BOOT presses and their fallbacks, Counter saving to the store and Face reading it (with the mood by parity), opening and closing every registered app without leaking screens or timers, and tearing the UI down mid-transition and starting it again |
| `test_face` | The Face model (`face_model.c`) without drawing: springs, tilt, flings, dizziness, surprise, blink rate, moods |
| `test_store` | The store and its file: types, missing keys, name limits, small buffers, erase, namespaces, reloading from the file (including strings with tabs and newlines) |

## How `test_ui` works

It runs LVGL with a flush that does nothing and a touchscreen it controls, and advances time by hand (`run_ms`). It acts like a user, by position and by visible text:

- `tap(x, y)`, `tap_text("Counter")` (scrolls the item into view first), `drag(from, dx, dy, hold_ms)`
- `swipe_home()`, `swipe_recents()`, `swipe_back()`, `swipe_card_up(name)`
- `solis_ui_button(...)` for the BOOT button, `sim_motion_override(...)` for motion

It finds controls by what a user sees, not by internals, except for Counter's buttons, found by position so they can be renamed freely.

## AddressSanitizer

Most C memory errors only show up as odd behaviour on the board. Run the tests with AddressSanitizer and UndefinedBehaviorSanitizer on the Mac before flashing anything that adds C code:

```sh
cd simulator
cmake -G Ninja -B build-asan -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
      -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-asan && ./build-asan/test_ui && ./build-asan/test_face && ./build-asan/test_store
```

## Checking that a test can fail

When adding a test for a bug or a feature, break the code on purpose once and watch the test fail: remove the save in `pause`, the `lv_timer_delete` in a `destroy`, or put the old structure back. Several tests here were checked that way, and a few checks turned out to need fixing.

## What only the board shows

Speed, memory pressure, real colours, touch feel, power and sleep, timing with other tasks, and anything about the sensors and buttons. For those, the firmware logs (see [Logging](Logging.md)); for a one-off check, a temporary probe in `app_main` that logs a result, removed afterwards.
