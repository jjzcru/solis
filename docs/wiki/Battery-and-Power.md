# Battery and Power

What the watch shows about its battery, and what it does to make it last.

## What the user sees

| | Where | Code |
| --- | --- | --- |
| The battery in the status bar | Home: filled to the level, a bolt while charging, the number if **Battery percentage** is on, yellow in Low Power Mode, red at 20 % or below | `ui/launcher/launcher_home.c` |
| The charge now, the time left, the last charge, two charts over 8 hours, the options | Settings → Battery | `ui/apps/settings/settings_app.c` |
| The low battery alert | Over everything, at 20 % and at 10 % | `ui/battery/solis_battery_alert.c` |
| The charging screen | Over everything for 3 s when the cable goes in | `ui/battery/solis_battery_charging.c` |
| The power off screen | Holding PWR | `ui/screen/solis_power_off.c` |

The three full-screen ones sit on LVGL's top layer, above apps and the edge gestures, and catch every touch. A BOOT press closes the one in front and does nothing else; any button cancels the power off screen.

## Following the battery

`ui/battery/solis_battery.c` reads `solis_platform_status()` once a second, with the screen off too, and records the last 8 hours in quarters of an hour: the level, how much was used off the charger, and whether it was plugged in. What it saves, and how it survives a restart, is in [Storage](Storage.md#battery-history).

- **Usage** counts only a new lowest level since the cable came out. The gauge wavers between two values, and counting each dip would add up.
- **Time left** is the level divided by the rate of use over those 8 hours, leaving out any quarter with charging in it. It needs half an hour off the charger and 3 % used; until then nothing is shown. It's an estimate: it assumes the next hours are like the last.
- **The last charge** runs from the first moment of charging until the cable is out.
- **The charts:** tapping a bar, or sliding across them, shows its time and value.

## The low battery alert

It shows once on the way down past 20 %, and once past 10 %. Not again as the gauge wavers, and not for a level the watch was already under when it started or was unplugged. The charger closes it.

If the screen was dark, the alert lights it with `solis_screen_light_up(ms, 100)`: without a touch or a button press it goes dark again after 15 s, even with Auto-lock at Never, and the alert is still there on waking.

## The charging screen

A soft chime plays first, at the Settings volume, and the screen comes once it's over, about a second later, so that drawing never disturbs the sound. Muted, or with Settings → Sound → **Charging sound** off, the screen comes at once. The cable is noticed within about a second. Starting the watch with the cable already in shows and plays nothing.

When the cable goes in, a ring fills with green up to the level, around the percentage and a bolt. A touch or a button press closes it.

On a lit screen it fades in over what's there, and out again, in 200 ms.

On a dark screen it's a glance, as on an iPhone: it fades in to 60 % of full as the eye sees it (about a third of the light), the ring fills, and it fades back to black before closing, so the page under it is never seen. Touching the watch, pressing a button or raising it meanwhile wakes it: the light fades up to full and the screen stays on for the usual timeout. That's `solis_screen_light_up(ms, percent)` and `solis_screen_wake_fully()` in `ui/screen/solis_screen.c`.

## Do Not Disturb

Settings → **Do Not Disturb**, or the Action Button. While it's on there's a moon beside the clock on Home, and:

- **sounds that play by themselves don't** (the charging chime). Those you ask for, such as the test sound, still play;
- **the screen doesn't light up by itself.** Plugging the cable into a dark watch shows nothing. On a lit one, the charging screen comes at once, without its chime;
- **the low battery alert makes no exception:** on a lit screen it shows; a dark one stays dark, and the alert is there once the screen is turned on.

Raise to wake, Tap to wake and the buttons work as always: those aren't the watch acting by itself.

It's on **by hand**, until turned off, or **every day** between two times, which may cross midnight; the same time twice is all day. Turned off by hand during those hours, it stays off until they're over and comes back the next day (after a restart, at once). Without the time there's no telling, so until the clock is set the schedule does nothing, and its page says so.

`ui/settings/solis_dnd.c` has the rules, and `solis_schedule.c` the part of a day; neither draws, and each has its own tests. Code about to make a sound or light the screen by itself asks `solis_settings_dnd_now()`; `solis_screen_light_up()` already does.

## Low Power Mode

Settings → Battery, or the alert's button. While it's on:

- the screen is half as bright as chosen;
- it turns off after 15 s (`SOLIS_LOW_POWER_TIMEOUT`);
- Raise to wake is paused.

The choices themselves are kept and come back afterwards. Code that needs what's in force uses `solis_settings_brightness_now()` and `solis_settings_screen_timeout_now()`. It ends by itself when a charge passes 80 %; turned on above that, it stays on.

Wi-Fi stays joined in Low Power Mode. Turning it off would save little (see below), and rejoining costs more than staying.

## With the screen off

`solis_platform_set_screen_on(false)` on the board (`firmware/main/main.c`):

1. **The panel's light goes off** (its brightness to 0).
2. **The processor slows down.** ESP-IDF's power management (`CONFIG_PM_ENABLE`) drops it from 240 to 40 MHz whenever nothing is running, and back for work. With the screen on, a lock keeps it at 240 MHz, so the UI is as fast as before.
3. **Wi-Fi listens less often.** It stays joined, but wakes its radio about once a second (`WIFI_PS_MAX_MODEM`, listen interval 10) instead of at each of the router's DTIM beacons. Anything sent to the watch waits at the router meanwhile, so it can arrive up to about a second late.

Espressif's averages for the ESP32-S3 chip alone, joined to Wi-Fi, at 160 MHz (from ESP-IDF's *Low Power Mode in Wi-Fi Scenarios*):

| | Radio wakes every beacon (DTIM 1) | Every 10 beacons (DTIM 10) |
| --- | --- | --- |
| Processor always at full speed | 40.1 mA | 38.2 mA |
| Slowing down when idle | 20.7 mA | 19.5 mA |
| Light sleep between beacons | 2.45 mA | 0.93 mA |

So staying joined is cheap, and the processor is where the power goes. These are Espressif's measurements, not this board's, which also powers a screen, touch panel, motion sensor and codec.

**Not done yet: light sleep**, the largest saving in that table. The processor stops between beacons, so everything that wakes the watch has to be reworked first: PWR is read over I2C ten times a second, BOOT is polled by a timer, touch is polled by LVGL, and Raise to wake reads the motion sensor. The USB console also stops in light sleep.

## Powering off

Holding PWR shows a slider; sliding it all the way saves the battery history and calls `solis_platform_power_off()`. A tap at the far end or a slide that stops short does nothing. If the watch is still running 2 s later, it says so.

On the board that sets bit 0 of the AXP2101's `COMMON_CONFIG` (`0x10`), which turns off every supply, leaving the register's other bits as they were. It's the only write `firmware/main/power.c` makes besides the interrupt flags. PWR turns the board on again.

Holding PWR for several seconds still powers the board off in the chip itself, whatever the software does.

## In the simulator

**C** plugs the charger in and out, **P** is PWR (hold it for the power off screen; sliding closes the window). Tests use `sim_battery`, `sim_brightness` and `sim_powered_off`.
