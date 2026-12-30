# Motion and Buttons

## Motion

`solis_platform_motion(&m)` reads the accelerometer and gyroscope, in **screen axes**: x points right, y down (as drawn), z out of the screen. It returns `false` if there's no sensor.

| Field | Unit | Notes |
| --- | --- | --- |
| `ax`, `ay`, `az` | g | Includes gravity. Face up reads `az = +1`; tilting the right edge down makes `ax` negative (the accelerometer feels the reaction pushing up) |
| `gx`, `gy`, `gz` | degrees per second | Rotation around each axis, right-handed |

So "downhill" on the screen is `(-ax, -ay)`; the Face app's pupils roll that way.

### On the board

The QMI8658 6-axis sensor on the shared I2C bus, through Waveshare's `qmi8658` driver (the one their `04_Immersive_block` example uses). It's opened at the driver's high address (`0x6B`), as Waveshare's example does, with the low address (`0x6A`) as a fallback. `qmi8658_init` sets ±8 g and ±512 °/s at 1 kHz; `firmware/main/main.c` also turns on the sensor's low-pass filters, as Waveshare's example does.

- **Axis mapping:** the chip sits rotated. Screen x is the sensor's −Y and screen y its −X, as in Waveshare's example. Screen z is the sensor's **+Z**: measured on the board, face up reads +0.98 g. Those three together aren't a proper rotation, so one of the x/y signs is likely wrong; it still needs checking by tilting the watch (right edge down should move Face's pupils right, bottom edge down should move them down). If one is wrong, flip that axis's acceleration and rotation signs in `solis_platform_motion`.
- **Gyroscope offset:** a still gyroscope reads a small rate (about 13.5, 4, −0.3 °/s on this board). At boot, `motion_init` averages 40 readings over 200 ms and subtracts them, unless the watch moved meanwhile (spread over 8 °/s), in which case it logs a warning and doesn't correct.
- At boot the log shows the offset and one reading: `motion: a=(-0.00, 0.01, 0.98) g, rate=(…) deg/s`.

### In the simulator

The keyboard tilts and spins a pretend watch, and `simulator/platform.c` computes the readings it would give: arrow keys tilt an edge down (up to 35°, levelling out when released), Q/E spin (420 °/s), space knocks it (a one-off 2.5 g jolt). Click the window first. Tests set readings directly with `sim_motion_override()` (`simulator/sim_platform.h`).

## Buttons

The **BOOT** button reaches the UI as `solis_ui_button(SOLIS_BUTTON_BOOT, press)`:

| `press` | When |
| --- | --- |
| `SOLIS_PRESS_CLICK` | 180 ms after release, if no second press followed |
| `SOLIS_PRESS_DOUBLE` | After the second press's release |
| `SOLIS_PRESS_LONG` | After 1.5 s, while still held |

A click and a double click never both happen. The open app's `button` hook gets the press first (return `true` if used); otherwise the launcher handles it: a click goes home, a double click opens recents. Counter uses click to count and long press to reset, and leaves double clicks to the launcher.

### On the board

BOOT is GPIO0 (also the strapping pin for download mode, which only matters while the board powers on). `firmware/main/main.c` registers it with Espressif's `button` component, which debounces and classifies presses.

The component calls back from the `esp_timer` task, whose stack is 3.5 KB. Handling a press there once overflowed it: a click in Face fell through to the launcher, going home rendered a snapshot, and the board rebooted with `A stack overflow in task esp_timer has been detected`. So the callback only queues the press with `lv_async_call`, under the display lock, and LVGL delivers it from its own task. Each press is logged (`BOOT: click`). See [Architecture](Architecture.md#threading).

### In the simulator

The **B** key, with the same timing rules, in `simulator/main.c`.

### PWR

Not wired up. It's connected to the AXP2101 power chip, not a GPIO, so it needs a driver for that chip (which the battery level needs too). Holding it is also how the chip powers the board off.
