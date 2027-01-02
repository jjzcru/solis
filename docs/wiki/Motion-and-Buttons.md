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

A click and a double click never both happen. The open app's `button` hook gets the press first (return `true` if used); otherwise the launcher handles it: a click goes home, a double click opens recents. Counter uses click to count and long press to reset, and leaves double clicks to the launcher. While the screen is off, a BOOT press only turns it on.

### On the board

**The Action Button.** Holding BOOT does what's chosen in Settings → Action Button: nothing (the default), Mute, Do Not Disturb, Low Power Mode, Airplane Mode, or opening any app. A banner says what was switched. An app that uses the long press itself comes first (Counter resets with it). `ui/screen/solis_action.c` has the list; new apps appear in it by themselves.

BOOT is GPIO0 (also the strapping pin for download mode, which only matters while the board powers on). `firmware/main/main.c` registers it with Espressif's `button` component, which debounces and classifies presses.

The component calls back from the `esp_timer` task, whose stack is 3.5 KB. Handling a press there once overflowed it: a click in Face fell through to the launcher, going home rendered a snapshot, and the board rebooted with `A stack overflow in task esp_timer has been detected`. So the callback only queues the press with `lv_async_call`, under the display lock, and LVGL delivers it from its own task. Each press is logged (`BOOT: click`). See [Architecture](Architecture.md#threading).

### In the simulator

The **B** key, with the same timing rules, in `simulator/main.c`.

### PWR: the screen off and on

**PWR** is the power button. A click turns the screen off and on, like a phone's side button; it reaches the UI as `solis_ui_button(SOLIS_BUTTON_PWR, SOLIS_PRESS_CLICK)`, and apps never see it. Holding it (`SOLIS_PRESS_LONG`) shows the power off screen (see [Battery and Power](Battery-and-Power.md#powering-off)). Holding it for several seconds powers the board off: the power chip does that itself, whatever the software does.

PWR is wired to the AXP2101 power chip, not a GPIO. `firmware/main/power.c` turns on the chip's power-key interrupt flags (`INTEN2`, `0x41`, bits 3 and 2: short and long press) and a task reads them (`INTSTS2`, `0x49`) ten times a second, clearing what it finds by writing 1s. Those two registers are the driver's only writes besides powering off, and `write_irq_reg` refuses any other: the chip also makes the supply rails. Presses are handed to the UI like BOOT's, with `lv_async_call` (logged as `PWR: click`). The chip's interrupt pin isn't needed.

In the simulator, the **P** key is PWR.

## The screen off and on

Like locking a phone (`ui/screen/solis_screen.c`, `solis_screen.h`):

| | How |
| --- | --- |
| Off | A PWR click, or no touch or button press for the timeout in Settings → Battery → **Auto-lock** (15 s, 30 s, 1 min, 5 min, Never; 30 s by default), or for 15 s in **Low Power Mode** |
| On | A PWR click, a BOOT press, a tap (Settings → Display & Brightness → **Tap to wake**, on by default), or **raising the watch** to look at it (**Raise to wake**, on by default; paused in Low Power Mode). The waking press or tap only wakes: it doesn't reach the app underneath. With Tap to wake off, a touch on the dark screen does nothing at all |

It fades out over 0.5 s and in over 0.3 s, by the panel's own brightness: blending the whole screen towards black would be slow to draw. The fade eases in and out, and is corrected for the eye (a gamma of 2.2): half the light looks about three quarters as bright, so a straight line would seem to do nothing and then drop at the end. The times are in `solis_screen.h`. From the start of the fade it counts as off, so a touch brings it back. Then the light goes off.

While it's off, everything keeps running (apps, Wi-Fi, the clock) but nothing is drawn: a black cover goes on LVGL's system layer, is drawn once, and then invalidation is switched off (`lv_display_enable_invalidation`), so no change is even recorded. Waking turns it back on and redraws the whole screen. (Pausing LVGL's refresh timer instead doesn't hold: LVGL resumes it by itself on the next change.) On the board, `solis_platform_set_screen_on` also sets the panel's brightness to 0, which turns the AMOLED's light off, slows the processor and makes Wi-Fi listen less often (see [Battery and Power](Battery-and-Power.md#with-the-screen-off)). The waking tap is ignored until the finger lifts (`lv_indev_wait_release`).

### Raise to wake

While the screen is off (and the option is on), the screen module reads the accelerometer ten times a second. `az` is +1 g with the screen facing up. With the arm hanging, the screen faces sideways (`az` below 0.35); looking at the watch turns it up. So the screen wakes when:

1. it faced sideways (`az` < 0.35), then
2. within 1.5 s it faces up (`az` > 0.65, with `|ax|` and `|ay|` under 0.75), and
3. stays facing up for 150 ms.

A watch lying on a table faces up all along and never faced sideways, so it doesn't wake by itself. Only the size of x and y is used, not their sign (one sign is still to be checked on the watch). The thresholds are first guesses, to tune on a wrist.

In the simulator, hold **R** for the arm hanging down; letting go is the raise.

Not yet: putting the panel itself to sleep (the BSP keeps the panel handle private), and light sleep for the chip while the screen is off.
