# solis wiki

> **solis** is a small app launcher and a set of apps for the [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C), a 1.75" round 466 × 466 touch screen on an ESP32-S3, written in C with [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/) and [LVGL](https://lvgl.io) 9.5.

The same UI code runs on the board, in a window on the Mac (with hot reload), and under headless tests. This wiki is the reference for how it's built and how to work on it. If you're new, read the first four pages in order; otherwise jump to what you need.

---

## 🚀 New here? Start with these

1. **[Getting Started](Getting-Started.md)**: install the tools, run the simulator, flash the board.
2. **[Architecture](Architecture.md)**: one UI, four hosts, and the platform seam that makes it possible.
3. **[Project Structure](Project-Structure.md)**: what lives where, and where a change goes.
4. **[Apps](Apps.md)**: the app interface and its lifecycle, and how to add an app.

## 🧩 Building apps

| Page | What it covers |
| --- | --- |
| [Apps](Apps.md) | `solis_app_t`, the lifecycle hooks, adding an app, the registry |
| [Launcher](Launcher.md) | Home, recents, gestures, running apps in the background, who deletes which screen |
| [Icons](Icons.md) | Phosphor icons by name, and how only the used ones are built in |
| [Springs and the Face App](Springs-and-Face.md) | Physical animation with springs, and the Face app as the worked example |

## 🔌 Platform services

| Page | What it covers |
| --- | --- |
| [Storage](Storage.md) | `solis_store.h`: a key-value store shared between apps (NVS on the board) |
| [Logging](Logging.md) | `SOLIS_LOGI` and friends, on the board and in the simulator |
| [Motion and Buttons](Motion-and-Buttons.md) | The accelerometer and gyroscope in screen axes, and the BOOT button |
| [Battery and Power](Battery-and-Power.md) | The battery page, alert and charging screen, Low Power Mode, what slows down with the screen off, powering off |
| [Wi-Fi and Sound](Wi-Fi-and-Sound.md) | Joining networks, setup from a phone (the setup hotspot), network time, the speaker |
| [Updates](Updates.md) | New versions over Wi-Fi, from GitHub releases or your Mac; publishing a release |

## 🛠 Working on it

| Page | What it covers |
| --- | --- |
| [Tasks and Editors](Tasks-and-Editors.md) | `tools/dev/sim.sh` and `fw.sh`, and the VS Code and Zed setups |
| [Hot Reload](Hot-Reload.md) | Swapping new UI code into the running simulator |
| [Testing](Testing.md) | The headless UI tests, the model and store tests, AddressSanitizer |
| [Board and Firmware](Board-and-Firmware.md) | The chips, startup, threading, memory settings, flashing and recovery |
| [Troubleshooting](Troubleshooting.md) | Problems already met, and their fixes |
| [Contributing](Contributing.md) | Git flow, commits, and keeping docs and tests in step |
| [Glossary](Glossary.md) | Terms used across the project |

---

## At a glance

- **Launcher** modelled on ESP-Brookesia's Phone system, adapted to a round screen: a status bar over pages of app icons, apps that keep running in the background, edge gestures (up: home; up and hold: recents; right from the left edge: back), and recents cards with snapshots.
- **Apps:** Face (eyes driven by the motion sensor, mood picked from Counter's saved count), Counter (taps, saved across reboots, also counts BOOT presses), About, and Settings (after ESP-Brookesia's: Wi-Fi with network time and setup from a phone, sound, brightness, battery, [date and time](Date-and-Time.md), device information).
- **Platform seam:** the UI reaches hardware only through `ui/include/solis_platform.h` and a few sibling headers (`solis_store.h`, `solis_log.h`), each implemented once for the board and once for the simulator.
- **Tooling:** a Mac simulator with hot reload, headless tests, generated icon fonts, and the same tasks in the terminal, VS Code and Zed.

This wiki is generated from [`docs/wiki/`](https://github.com/jjzcru/solis/tree/develop/docs/wiki) in the repository; edit it there, not here. See [Contributing](Contributing.md).
