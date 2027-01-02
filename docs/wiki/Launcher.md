# Launcher

The launcher (`ui/launcher/`) is modelled on ESP-Brookesia's Phone system with its default dark stylesheet, adapted to a round 466 × 466 screen. Its public API is `ui/include/solis_launcher.h`.

## Views

One of three views is showing: `HOME`, `APP` (one app on screen) or `RECENTS`.

| From | Action | To |
| --- | --- | --- |
| HOME | Tap an icon | APP |
| HOME | Swipe up from the bottom and hold (if any app is running) | RECENTS |
| APP | Quick swipe up from the bottom, back, or a BOOT click | HOME (the app keeps running) |
| APP | Swipe up from the bottom and hold, or a BOOT double click | RECENTS |
| RECENTS | Tap a card | APP |
| RECENTS | Quick swipe up, back, a BOOT click, or closing the last app | HOME |

`launcher.c` owns the state: the view, the home screen, the recents screen (when showing) and the running apps. `launcher_home.c`, `launcher_recents.c` and `launcher_gesture.c` only build UI and call the public API (`solis_launcher_open`, `_home`, `_recents`, `_back`, `_close`, `_button`).

## Running apps

Running apps are kept most recently used first, at most `SOLIS_LAUNCHER_MAX_RUNNING` (4). Each holds the app, its screen, and a snapshot of that screen for its recents card.

| Event | What happens |
| --- | --- |
| Open an app that isn't running | If 4 are running, the least recently used is closed. A new black screen is created, `create(screen)` builds it, and it goes to the front |
| Open an app that's running | It moves to the front, `resume()` is called, and its existing screen is shown again |
| Leave an app (home or recents) | Its screen is snapshotted (`lv_snapshot_take`, 466 × 466 RGB565 = 434 KB) and `pause()` is called. The screen is kept |
| Close an app | `destroy()` is called, then its screen and snapshot are freed |

## Who deletes which screen

Getting this wrong crashes LVGL:

| Screen | Created | Deleted |
| --- | --- | --- |
| Home | Once, by `solis_launcher_start` | Only by `solis_launcher_stop` |
| An app's screen | When the app opens | When the app closes. If it's on screen, the transition to home deletes it when the animation ends |
| Recents | Each time recents opens | By the transition that leaves it |

Transitions use `lv_screen_load_anim` with a 200 ms fade; its last argument (delete the old screen) is `true` only when leaving recents or closing the visible app. During a transition, new navigation requests are ignored.

When closing an app from recents, its card shows that app's snapshot, which closing frees; the card's contents are removed first, so LVGL never draws freed memory.

`solis_launcher_stop()` undoes everything `start` created (for [Hot Reload](Hot-Reload.md)): it loads a blank screen first, which also completes a transition in progress, then closes every app and deletes home, recents, the gesture areas and the status timer.

## Gestures

`launcher_gesture.c` puts two invisible, clickable areas on LVGL's top layer, above every screen:

| Area | Gesture | Action |
| --- | --- | --- |
| Bottom edge, 240 × 40 px | Swipe up ≥ 50 px, released within 800 ms | Home |
| Bottom edge | Swipe up ≥ 50 px and hold ≥ 800 ms | Recents (without waiting for the release) |
| Left edge, 28 × 240 px (in apps and recents) | Swipe right ≥ 50 px | Back: the app's `back()` first, then home |

A white bar at the bottom grows with the upward swipe and shrinks back when released, like Brookesia's gesture indicator. The thresholds are Brookesia's defaults.

## Home and recents

- **Appearance:** dark, or light from Settings → Appearance. The colours are in `launcher_internal.h`; home is built once and repaints itself when it changes. **Automatic** is light between two times of day, 7:00 to 19:00 at first, and dark the rest: the launcher asks `solis_settings_refresh_light()` every second. Until the clock is set, whichever it was last stays, even after a restart. Settings redraws the page shown, except one with something half typed or a wheel being turned, which changes on leaving it. Apps keep their own colours on black, and the lock, charging and alert screens stay black, as on an iPhone. In Airplane Mode the status bar shows a plane on the left, and in [Do Not Disturb](Battery-and-Power.md#do-not-disturb) a moon between the clock and the battery.
- **Home:** a status bar (Wi-Fi, clock and battery, from `solis_platform_status`, refreshed every second; the clock stays in the middle, with Wi-Fi on its left and the battery on its right; the battery fills up to the level, with a bolt in it while charging and the number if Settings → Battery → **Battery percentage** is on, is the same size either way, and is yellow in Low Power Mode) over a horizontally scrolling row of pages. Each page is a 2 × 2 grid of 140 px cells with 98 px icons that shrink to 88 px while pressed; dots at the bottom show the page. Brookesia's sizes, with a smaller grid so icons stay inside the circle.
- **Recents:** free memory at the top (if the platform reports it), a scrolling row of round cards with each app's snapshot (or its icon if there was no memory for one), and a trash button. Swiping a card up closes that app; closing the last app goes home.

## Buttons

`solis_launcher_button()` offers a hardware press to the open app's `button` hook first. If it isn't used: a click goes home, a double click opens recents, a long press does nothing. See [Motion and Buttons](Motion-and-Buttons.md).
