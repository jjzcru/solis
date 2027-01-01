# Getting Started

## One command

On an Apple Silicon Mac with the Xcode command line tools and [Homebrew](https://brew.sh), from the repository root:

```sh
tools/dev/setup.sh              # everything
tools/dev/setup.sh --no-idf     # the simulator only
```

It installs only what's missing (it never upgrades packages you already have, and uses any Node.js already installed), clones and installs ESP-IDF 5.5.7 into `$IDF_PATH` (default `~/esp/esp-idf`) if it isn't there, then builds and tests the simulator and builds the firmware. Rerun it any time; with everything in place it takes seconds. The first run takes a while: ESP-IDF's toolchain and LVGL are large downloads.

The rest of this page is what it does, step by step, and how to use the result.

## Requirements

An Apple Silicon Mac with [Homebrew](https://brew.sh) in `/opt/homebrew`.

```sh
brew install cmake ninja sdl2 node watchexec python@3.12
```

- **cmake, ninja**: the simulator's build.
- **sdl2**: the simulator's window.
- **node**: generates the icon fonts during every build (see [Icons](Icons.md)).
- **watchexec**: hot reload (see [Hot Reload](Hot-Reload.md)).
- **python@3.12**: ESP-IDF's Python environment.

For the board, **ESP-IDF 5.5.5 or newer** (developed with 5.5.7), installed in `~/esp/esp-idf`:

```sh
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.7 --recursive --depth 1 --shallow-submodules https://github.com/espressif/esp-idf.git
cd esp-idf
PATH="/opt/homebrew/opt/python@3.12/libexec/bin:$PATH" ./install.sh esp32s3
```

If ESP-IDF lives elsewhere, set `IDF_PATH`; the task scripts use it.

## The simulator

From the repository root:

```sh
tools/dev/sim.sh run          # configure if needed, build, open the window
tools/dev/sim.sh run face     # start inside an app
tools/dev/sim.sh watch        # hot reload: rebuild and swap in the UI on every save
tools/dev/sim.sh test         # the tests
```

The first build downloads LVGL from GitHub and the icon tools from npm. Expect around 10 minutes, almost all of it download; later builds take seconds.

In the window:

| Input | Does |
| --- | --- |
| Mouse click / drag | Touch / swipe |
| Arrow keys | Tilt the watch (the motion sensor) |
| Q / E | Spin it |
| Space | Knock it |
| C | Plug the charger in and out |
| B | The BOOT button (click, double click, hold 1.5 s) |
| P | The power button (PWR): a click turns the screen off and on |
| R | Hold: the arm hanging down. Let go: raising the watch, which wakes the screen (raise to wake) |

Click the window first so it receives the keys.

The simulator binaries also take options directly: `./build/simulator/solis_sim --app counter --app about --recents --screenshot out.bmp` opens two apps, shows recents and saves a picture instead of opening a window.

## The board

Plug the board in over USB-C. It appears as `/dev/cu.usbmodem…`; there's no driver to install.

```sh
tools/dev/fw.sh flash-monitor   # build, flash, then show the board's logs (exit with Ctrl+])
```

`fw.sh` sets up ESP-IDF by itself and finds the port. Only one program can use the port at a time, so close any monitor before flashing; `fw.sh` says so if one is open.

**Before the first flash**, back up Waveshare's factory firmware if you might want it back (it takes a few minutes and contains saved Wi-Fi passwords, so keep it out of git):

```sh
cd firmware && . ~/esp/esp-idf/export.sh
esptool.py --chip esp32s3 -p /dev/cu.usbmodem* read_flash 0 0x2000000 factory.bin
```

**If flashing hangs at "Connecting…"**: hold **BOOT**, power-cycle the board, release BOOT, flash again, then power-cycle once more. The bootloader is in ROM, so this always works: flashing bad firmware can't brick the board.

## Next

- [Tasks and Editors](Tasks-and-Editors.md) for VS Code and Zed.
- [Architecture](Architecture.md) for how it fits together.
- [Apps](Apps.md) to write one.
