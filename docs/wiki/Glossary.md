# Glossary

| Term | Meaning |
| --- | --- |
| **App** | One `solis_app_t`: id, name, icon, colour and lifecycle hooks. See [Apps](Apps.md) |
| **AXP2101** | The board's power chip: charging, battery level, the PWR button. No driver yet |
| **Background** | An app that's running but not on screen: its screen and state are kept, `pause` was called |
| **BOOT** | The side button on GPIO0; also the pin that selects download mode at power-on |
| **BSP** | Board support package: Waveshare's `esp32_s3_touch_amoled_1_75c` component, which knows the board's pins and chips |
| **clangd** | The C language server Zed (and VS Code's clangd extension) use for code intelligence |
| **CO5300** | The display's driver chip, on QSPI |
| **CodeLLDB** | The debug adapter Zed uses for native programs |
| **`compile_commands.json`** | The exact compiler command for each file, written by each build; editors read it |
| **Damping** | How quickly a spring stops oscillating: 1 settles without overshoot, lower bounces |
| **Display lock** | `bsp_display_lock()` / `unlock()`: the mutex around LVGL on the board |
| **ESP-IDF** | Espressif's SDK and build system for the ESP32 (`idf.py`) |
| **`esp_timer` task** | ESP-IDF's high-priority task that runs timer callbacks, including the button component's; small stack (3.5 KB) |
| **Frequency (spring)** | How fast a spring responds, in radians per second |
| **git-flow** | The branching model: `main` released, `develop` integration, `feature/*` work. See [Contributing](Contributing.md) |
| **Hot reload** | Swapping new UI code into the running simulator. See [Hot Reload](Hot-Reload.md) |
| **Launcher** | Home, recents, gestures and running apps. See [Launcher](Launcher.md) |
| **Layer (LVGL)** | The top, system and bottom layers drawn above or below every screen; LVGL 9 counts them as screens |
| **`lv_async_call`** | Queues a function to run in the LVGL task: how driver callbacks hand events to the UI |
| **LVGL** | The embedded UI library (9.5) |
| **Model (Face)** | `face_model.c`: the face's behaviour as plain C, separate from drawing |
| **Monitor** | `idf.py monitor`: the board's logs over USB, with crash decoding. Holds the port while open |
| **NVS** | ESP-IDF's key-value store in flash; the board's implementation of the store |
| **Phosphor** | The icon set (MIT). See [Icons](Icons.md) |
| **Platform seam** | The headers through which `ui/` reaches the host, each implemented for the board and the simulator. See [Architecture](Architecture.md) |
| **PSRAM** | The 8 MB external RAM; large allocations go there |
| **QMI8658** | The 6-axis motion sensor (accelerometer and gyroscope) |
| **Recents** | The screen of cards for running apps |
| **Screen axes** | x right, y down, z out of the screen: the frame motion readings use |
| **Simulator** | The Mac build that runs `ui/` in an SDL window (`solis_sim`, `solis_sim_hot`) |
| **Snapshot** | An app's screen rendered to an image for its recents card (434 KB each) |
| **Spring** | `solis_spring_t`: a value that chases a target with physical-looking motion. See [Springs and the Face App](Springs-and-Face.md) |
| **Store** | `solis_store.h`, the key-value store apps share. See [Storage](Storage.md) |
| **Task scripts** | `tools/dev/sim.sh` and `fw.sh`, which every editor's tasks call. See [Tasks and Editors](Tasks-and-Editors.md) |
| **watchexec** | The file watcher behind hot reload |
