# solis

A tiny app launcher and apps for the [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C), built with ESP-IDF and LVGL.

It is at the very start: one screen with a touch button. The launcher comes next.

## Layout

- `ui/`: screens and app logic, shared by both builds. Hardware is reached only through `solis_platform.h`.
- `simulator/`: runs `ui/` in a window on the Mac.
- `firmware/`: ESP-IDF project that runs `ui/` on the board.

## Simulator

```sh
brew install cmake ninja sdl2
cd simulator
cmake -G Ninja -B build
cmake --build build && ./build/solis_sim
```

The mouse acts as touch. Run the tests with `ctest --test-dir build`, or save the screen with `./build/solis_sim --screenshot out.bmp`.

## Firmware

Needs ESP-IDF 5.5.5 or newer (developed with 5.5.7).

```sh
. ~/esp/esp-idf/export.sh
cd firmware
idf.py build
idf.py -p /dev/cu.usbmodem* flash monitor
```

Exit the monitor with `Ctrl+]`.

Flashing replaces the factory firmware. Back up the whole flash first if you want to be able to return to it:

```sh
esptool.py --chip esp32s3 -p /dev/cu.usbmodem* read_flash 0 0x2000000 factory.bin
```
