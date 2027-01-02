# Troubleshooting

Problems already met on this project, and their fixes.

## Setup and builds

| Symptom | Cause | Fix |
| --- | --- | --- |
| Simulator build: `immintrin.h: This header is only meant to be used on x86` | An old Intel Homebrew in `/usr/local` has its own SDL2, and Apple clang searches `/usr/local/include` before any `-isystem` path | Already handled: `simulator/CMakeLists.txt` sets `CMAKE_NO_SYSTEM_FROM_IMPORTED` so SDL's headers come first. Retiring the Intel Homebrew is the long-term fix |
| The first configure takes 10+ minutes | CMake clones LVGL from GitHub; the time is download, not CPU | Once per build directory. To reuse an existing clone: `-DFETCHCONTENT_SOURCE_DIR_LVGL=<path>/build/_deps/lvgl-src` |
| `cmake` on the PATH is an x86 binary | `/usr/local/bin/cmake` is the old Intel Homebrew's, running under Rosetta | It works; put `/opt/homebrew/bin` first. The scripts and editor configs already do |
| `export.sh`: venv `idf5.5_py3.9_env` not found | macOS's Python 3.9 found before Homebrew's 3.12 | Put `/opt/homebrew/opt/python@3.12/libexec/bin` first, or use `tools/dev/fw.sh` |
| `idf.py: command not found`, or tasks fail with `&&` errors | Nushell: ESP-IDF's `export.sh` doesn't support it, and Nushell rejects `&&` | Use the scripts (zsh); editor tasks force zsh |
| `solis icons: Node.js not found` | No Node on the PATH or in the usual places | `brew install node`, or pass `-DSOLIS_NODE=/path/to/node` |
| A firmware option in `sdkconfig.defaults` has no effect | `firmware/sdkconfig` already exists and wins | Delete `firmware/sdkconfig` and rebuild |

## Board

| Symptom | Cause | Fix |
| --- | --- | --- |
| `Could not open /dev/cu.usbmodem…, the port is busy` | A monitor (yours or an editor task) holds the port | Close it (`Ctrl+]`); `fw.sh` reports this before trying |
| Flashing stuck at "Connecting…" | The chip isn't listening | Hold BOOT, power-cycle, release, flash, power-cycle |
| Reboots with `A stack overflow in task esp_timer` | UI work in a driver callback (fixed for BOOT) | Queue it with `lv_async_call`; see [Architecture](Architecture.md#threading) |
| The status bar clock shows `--:--` | The clock isn't set: it's lost when the watch powers off, and needs Wi-Fi to be set by itself | Connect Wi-Fi, or set it in Settings → General → Date & Time |
| Face's pupils roll the wrong way when tilted | An x/y axis sign; one is still unverified | Flip that axis in `solis_platform_motion` (see [Motion and Buttons](Motion-and-Buttons.md)) |

## UI

| Symptom | Cause | Fix |
| --- | --- | --- |
| A thin light line around shapes covered by a clipped child | The covered shape is the clipping object's own background, so its anti-aliased edge and the child's are drawn separately | Make it a child of the clipping object instead (see [Springs and the Face App](Springs-and-Face.md)) |
| An object stays in the top-left corner | Skipping `lv_obj_align` when the offsets are unchanged: a new object's are already (0, 0) | Also compare the alignment |
| LVGL logs `Failed to open image` after closing an app | Something still draws an image whose buffer was freed | Remove the image before freeing (recents does) |
| A list doesn't scroll when the drag starts on text or a card | LVGL starts a drag on the *clickable* object under the finger and scrolls its nearest scrollable parent. If the list itself isn't clickable, a drag on non-clickable children lands on the screen, which doesn't scroll | Make the scrolling container clickable (`LV_OBJ_FLAG_CLICKABLE`); Settings' list does |
| Phone setup: the page doesn't open by itself after joining the watch's network (`Solis-…`, or its own name) | Some phones only check for a captive portal now and then, or keep using mobile data because the hotspot has no internet | Open `http://192.168.4.1` in the browser. If the phone offers to "keep" or "use this network without internet", accept |
| Phone setup: the page stops answering while the watch joins | Joining moves the watch's radio, and its hotspot, to your network's channel; the phone reconnects after a moment | Wait; the page keeps asking and shows the result. The watch shows it too |
| A screen count is "wrong" in a test | LVGL 9 counts its three layers (top, system, bottom) as screens | Compare against a baseline, not 1 |
