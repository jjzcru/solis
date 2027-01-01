# solis

A small app launcher and apps for the [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C), a 1.75" round touch screen on an ESP32-S3, built with ESP-IDF and LVGL.

> 📖 **Full documentation lives in the [project wiki](https://github.com/jjzcru/solis/wiki)**, generated from [`docs/wiki/`](docs/wiki/Home.md). This README is a quick introduction.

- **Launcher** modelled on [ESP-Brookesia](https://github.com/espressif/esp-brookesia)'s Phone system, adapted to the round screen: pages of app icons under a status bar, apps that keep running in the background, edge gestures (up: home; up and hold: recents; right from the left edge: back), and recents cards with snapshots.
- **Apps:** Face (eyes that follow the motion sensor, with spring physics), Counter (saved across reboots), About, and Settings (after ESP-Brookesia's: Wi-Fi with network time and setup from a phone, sound, brightness, battery, date and time, device information).
- **One UI, several hosts:** the same `ui/` code runs on the board, in a window on the Mac with hot reload, and under headless tests.

## Getting started

### 1. Prerequisites

An Apple Silicon Mac with the Xcode command line tools and [Homebrew](https://brew.sh):

```sh
xcode-select --install          # if you don't have them yet
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
```

### 2. Set everything up

From the root of the repository:

```sh
tools/dev/setup.sh              # add --no-idf for the simulator only
```

It installs whatever is missing (Homebrew packages, and ESP-IDF 5.5.7 in `~/esp/esp-idf` or `$IDF_PATH`), then builds and tests the simulator and builds the firmware. It never upgrades what you already have, uses any Node.js already installed, and is safe to rerun. The first run takes a while (ESP-IDF's toolchain and LVGL are large downloads); later runs take seconds.

### 3. Run the simulator

```sh
tools/dev/sim.sh run            # open the simulator
tools/dev/sim.sh run face       # ...inside an app (face, counter, about)
tools/dev/sim.sh watch face     # hot reload: the window stays open and ui/ swaps in on every save
tools/dev/sim.sh test           # the tests
```

In the window: the mouse is touch, the **arrow keys** tilt the watch, **Q**/**E** spin it, **space** knocks it, **B** is the BOOT button, **P** the power button (screen off and on; hold it to power off), **C** plugs the charger in and out, and holding **R** lowers your arm (let go to raise it: raise to wake). Click the window first so it gets the keys.

### 4. Flash the board

Plug the board in over USB-C, then:

```sh
tools/dev/fw.sh flash-monitor   # build, flash, and show the board's logs (exit with Ctrl+])
```

- Only one program can use the board's port: close any open monitor before flashing (`fw.sh` checks).
- If flashing hangs at "Connecting…": hold **BOOT**, power-cycle the board, release, flash again, then power-cycle once more. Bad firmware can't brick the board.
- Before the very first flash you may want to back up Waveshare's factory firmware; see [Getting Started](docs/wiki/Getting-Started.md).

### All commands

| Command | Does |
| --- | --- |
| `tools/dev/setup.sh [--no-idf]` | Install what's missing, build and test everything |
| `tools/dev/sim.sh build` | Build the simulator and tests |
| `tools/dev/sim.sh run [app]` / `run-app` | Open the simulator (`run-app` asks which app) |
| `tools/dev/sim.sh watch [app]` / `watch-app` | Hot reload |
| `tools/dev/sim.sh test` | Run the tests |
| `tools/dev/sim.sh reconfigure` | Rerun CMake |
| `tools/dev/fw.sh build` | Build the firmware |
| `tools/dev/fw.sh flash` / `monitor` / `flash-monitor` | Flash the board, show its logs, or both |

The scripts run under zsh from any shell (Nushell included). The same tasks are set up for [VS Code and Zed](docs/wiki/Tasks-and-Editors.md).

## Layout

| Path | What |
| --- | --- |
| `ui/` | The launcher and apps, shared by every host. Reaches hardware only through `ui/include/solis_platform.h` and its siblings |
| `simulator/` | The Mac host: window, hot reload, stand-ins, tests |
| `firmware/` | The ESP-IDF project for the board |
| `tools/` | Task scripts (`dev/`) and the icon font generator (`icons/`) |
| `docs/wiki/` | The documentation, published to the GitHub wiki |

## Documentation

| Topic | Page |
| --- | --- |
| How it fits together | [Architecture](docs/wiki/Architecture.md), [Project Structure](docs/wiki/Project-Structure.md) |
| Writing apps | [Apps](docs/wiki/Apps.md), [Launcher](docs/wiki/Launcher.md), [Icons](docs/wiki/Icons.md), [Springs and the Face App](docs/wiki/Springs-and-Face.md) |
| Platform services | [Storage](docs/wiki/Storage.md), [Logging](docs/wiki/Logging.md), [Motion and Buttons](docs/wiki/Motion-and-Buttons.md), [Battery and Power](docs/wiki/Battery-and-Power.md), [Wi-Fi and Sound](docs/wiki/Wi-Fi-and-Sound.md) |
| Working on it | [Tasks and Editors](docs/wiki/Tasks-and-Editors.md), [Hot Reload](docs/wiki/Hot-Reload.md), [Testing](docs/wiki/Testing.md), [Board and Firmware](docs/wiki/Board-and-Firmware.md), [Troubleshooting](docs/wiki/Troubleshooting.md), [Contributing](docs/wiki/Contributing.md) |

## Contributing and releases

- Branches follow git-flow: work lands on `develop` through `feature/*` branches; `main` holds releases, tagged with their version (`0.1.0`). See [Contributing](docs/wiki/Contributing.md).
- The documentation is `docs/wiki/`. The **Wiki** workflow (`.github/workflows/wiki.yml`) publishes it to the GitHub wiki when a pull request into `main` changes it, or when run by hand from the Actions tab.

