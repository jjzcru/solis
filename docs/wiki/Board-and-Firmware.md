# Board and Firmware

## The board

[Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C):

| Part | Chip | Used for | In solis |
| --- | --- | --- | --- |
| Microcontroller | ESP32-S3R8: 2 × 240 MHz, 512 KB SRAM, 8 MB octal PSRAM, Wi-Fi, Bluetooth LE | Everything | Yes. Wi-Fi as a station, with SNTP for the clock (`firmware/main/wifi.c`); Bluetooth not yet |
| Flash | 32 MB | Code, NVS, files | Two 7.9 MB places for the app, 24 KB NVS, 16 MB set aside for files |
| Display | CO5300, 466 × 466 AMOLED, QSPI | The screen | Through the BSP; brightness from Settings |
| Touch | CST9217, I2C | Touch | Through the BSP |
| Motion | QMI8658 accelerometer + gyroscope, I2C | Tilt, turns, knocks | Yes, see [Motion and Buttons](Motion-and-Buttons.md) |
| Power | AXP2101, I2C 0x34 | Charging, battery level, PWR button | Battery level and charging (`firmware/main/power.c`; it writes only the interrupt flags, and the power off bit when asked to); PWR button: clicks and long presses, through the chip's interrupt flags |
| Real-time clock | None | | Waveshare's introduction mentions one, but [the schematic](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/main/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf) has none and nothing answers at I2C 0x51. The time is lost at power off. A board with a PCF85063A would use it (`firmware/main/clock_chip.c`) |
| Audio | ES8311 (speaker out), ES7210 (2 mics in), I2S | Sound | Speaker: the chime, at the Settings volume (`firmware/main/sound.c`). Mics not yet |
| Buttons | BOOT (GPIO0), PWR (AXP2101) | Input | Both. PWR turns the screen off and on, and held, shows the power off screen |

The BSP is `waveshare/esp32_s3_touch_amoled_1_75c` 3.0.1, pinned in `firmware/main/idf_component.yml` with `waveshare/qmi8658` and `espressif/button`. It covers display, touch, brightness, I2C, audio and SPIFFS; not the IMU, power chip or buttons. There's no vibration motor or SD slot.

## Startup and threading

See [Architecture](Architecture.md#startup). In short: `app_main` mounts NVS, starts the display (which starts the LVGL task), starts the UI under the display lock, then sets up the buttons and motion sensor and returns. Driver callbacks hand events to LVGL with `lv_async_call` (see [Architecture](Architecture.md#threading)).

## Memory and configuration

| Setting (`firmware/sdkconfig.defaults`) | Why |
| --- | --- |
| 8 MB octal PSRAM at 80 MHz | Screens of background apps and snapshots |
| `CONFIG_LV_USE_CLIB_MALLOC=y` | LVGL allocates with `malloc` instead of a fixed 64 KB pool. Blocks of 16 KB or more go to PSRAM automatically (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`) |
| `CONFIG_LV_USE_SNAPSHOT=y` | Recents cards. Without memory for one, the card shows the app's icon |
| Montserrat 14, 16, 28, 48 | The only text fonts compiled in; `simulator/lv_conf.h` enables the same set. Icons have their own fonts |
| `CONFIG_LWIP_IPV6_AUTOCONFIG=y` | A global IPv6 address, when the router announces one |
| `CONFIG_PM_ENABLE=y` | Lets the processor slow down with the screen off. See [Battery and Power](Battery-and-Power.md#with-the-screen-off) |
| Console on USB Serial/JTAG | Logs out of the USB-C port |

`firmware/sdkconfig` is generated from the defaults and isn't committed. After changing `sdkconfig.defaults`, delete `firmware/sdkconfig` so the next build picks the change up.

**Debug builds.** The firmware is compiled for speed. To compile it for debugging, copy `.env.example` to `.env` and set `SOLIS_DEBUG=1`; every `tools/dev/fw.sh` command then uses the debug build, in `firmware/build-debug/` with its own `sdkconfig` (delete that folder after changing `sdkconfig.defaults`). For one command: `SOLIS_DEBUG=1 tools/dev/fw.sh build`. Running `idf.py` directly doesn't read `.env`.

**Partitions** (`firmware/partitions.csv`):

| Name | At | Size | Holds |
| --- | --- | --- | --- |
| `nvs` | `0x9000` | 24 KB | Settings and data ([Storage](Storage.md)) |
| `phy_init` | `0xF000` | 4 KB | Radio calibration |
| `otadata` | `0x10000` | 8 KB | Which of the two below to start |
| `ota_0`, `ota_1` | `0x20000`, `0x810000` | 7.9 MB each | Solis: one runs, the other takes the next [update](Updates.md) |
| `files` | `0x1000000` | 16 MB | Nothing yet |

Everything the chip starts from is in the first 16 MB. A change of this table needs a flash over the cable; leaving `nvs` where it is keeps the settings.

The app is about 1.8 MB, so 77% of its place is free.

## Flashing

```sh
tools/dev/fw.sh flash-monitor
```

- The board appears as `/dev/cu.usbmodem…`: the ESP32-S3's own USB, no driver needed.
- **Only one program can use the port.** Close the monitor (`Ctrl+]`) before flashing; `fw.sh` checks.
- **If it hangs at "Connecting…":** hold **BOOT**, power-cycle, release, flash again, then power-cycle once more. The ROM bootloader always answers, so bad firmware can't brick the board.
- **Factory firmware:** back it up before the first flash (see [Getting Started](Getting-Started.md)); restore with `esptool.py --chip esp32s3 -p … write_flash 0 factory.bin`. Keep the dump out of git (`*.bin` is ignored): it can contain Wi-Fi passwords.

## Reading crashes

`tools/dev/fw.sh monitor` decodes a panic's backtrace into `file:line`, as long as `firmware/build/` matches what's on the board. Common ones:

| Message | Usually |
| --- | --- |
| `LoadProhibited` / `StoreProhibited` | A bad pointer; `EXCVADDR: 0x00000000` is `NULL` |
| `A stack overflow in task <name> has been detected` | That task's stack is too small for what ran on it, often UI work in a driver task (see [Architecture](Architecture.md#threading)) |
| `Task watchdog got triggered` | A task didn't yield for 5 s |
| `CORRUPT HEAP` | An earlier overflow or double free; reproduce in the simulator under AddressSanitizer |
