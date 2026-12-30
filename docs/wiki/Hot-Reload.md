# Hot Reload

`tools/dev/sim.sh watch [app]` keeps the simulator window open and swaps in the new UI every time you save a file in `ui/`, reopening the app you were in. A save to a reload takes about a second.

## Limits

- **State in the apps' own `static` variables resets** on every reload, because it lives in the code being replaced. State in the [store](Storage.md) survives.
- **Changes to `simulator/`** (the window, `platform.c`, `hot_reload.h`) aren't reloaded: restart `watch`.
- Changes to CMake files are picked up on the next `.c`/`.h` save.

## How it works

`solis_sim_hot` (`simulator/main.c` built with `SOLIS_HOT`, plus `simulator/hot_reload.h`).

**The split.** The UI is built a second time as `libsolis_ui_hot.so`, a loadable module containing only `ui/` (and its icon fonts). It's compiled with LVGL's headers but not linked against LVGL: its references to LVGL and to the platform functions stay unresolved (`-undefined dynamic_lookup` on macOS). `solis_sim_hot` links all of LVGL (`WHOLE_ARCHIVE`, since the UI may use parts the executable doesn't) and exports it. So there's exactly one LVGL, display and input device, and they live in the part that's never reloaded.

**The calls.** `main.c` calls the UI only through a small table (`ui_api_t`: init, deinit, open, recents, button, current, the app list). The normal build fills it with the linked-in functions; the hot build fills it with `dlsym`.

**A reload**, when the library file changes and has stopped changing for one 250 ms poll:

1. Copy the new library to a unique file name and `dlopen` it. (The linker rewrites the file in place and `dlopen` caches by path, so each build gets its own copy.) If loading fails, keep running the current build.
2. Remember the open app's id as a string: the app's struct lives in the old library.
3. Call the old `solis_ui_deinit()`: it shows a blank screen (completing any transition), closes every app through `destroy`, and deletes home, recents, the gesture areas and the status timer.
4. Check no LVGL timer still points into the old library. If one does, an app's `destroy` missed it: the old library stays loaded, with a warning, instead of crashing.
5. `dlclose` the old library and delete its copy.
6. Call the new `solis_ui_init()` and reopen the remembered app.

**Driving it.** `sim.sh watch` starts `solis_sim_hot` and `watchexec --shell=zsh`, which rebuilds only the `solis_ui_hot` target when a `.c`, `.h` or `.txt` file under `ui/` changes. It then waits on the simulator; a trap stops both when either ends.

Step 3 is covered by `test_ui`: it tears the UI down mid-transition, starts it again, and checks nothing is left behind (see [Testing](Testing.md)).
