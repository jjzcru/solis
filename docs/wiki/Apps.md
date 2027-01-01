# Apps

An app is one `solis_app_t` (`ui/include/solis_app.h`). Each app file exports exactly that struct and keeps everything else `static`; `ui/apps/apps.c` lists the apps in the order the launcher shows them.

```c
typedef struct solis_app {
    const char *id;     /* stable, lowercase: also its namespace in the store */
    const char *name;   /* shown under the icon */
    const char *icon;   /* a SOLIS_ICON_* name */
    uint32_t color;     /* icon colour, 0xRRGGBB */

    void (*create)(lv_obj_t *screen);   /* required */
    void (*destroy)(void);
    void (*pause)(void);
    void (*resume)(void);
    bool (*back)(void);
    bool (*button)(solis_button_t button, solis_press_t press);
} solis_app_t;
```

## Lifecycle

The lifecycle follows ESP-Brookesia's: an app keeps running in the background after you leave it, until it's closed from recents, or the launcher needs room (at most `SOLIS_LAUNCHER_MAX_RUNNING`, 4, run at once; the least recently used is closed).

```
create ──▶ [running] ──pause──▶ [background] ──resume──▶ [running]
                 └──────────────── destroy (closed) ◀──────────┘
```

| Hook | Called when | Use it to |
| --- | --- | --- |
| `create` | The app opens | Build the UI on `screen`: black, not scrollable. Load saved state |
| `destroy` | The app is closed (also when it's closed while in the background) | Delete what LVGL won't delete with the screen: `lv_timer`s, animations on other objects, `malloc`ed memory. Save state |
| `pause` / `resume` | It goes to the background / comes back | Stop work nobody can see (fast timers, sensors), save state so other apps see it; refresh on return |
| `back` | The back gesture | Return `true` if the app handled it (closing a sub-page); otherwise the launcher goes home |
| `button` | A hardware button. See [Motion and Buttons](Motion-and-Buttons.md) | Return `true` if the app used the press; otherwise a click goes home and a double click opens recents |

Rules that the tests enforce or that bugs taught:

- **Keep the edges clear.** The bottom ~40 px and the left ~28 px belong to the navigation gestures.
- **`destroy` must undo `create`.** A forgotten `lv_timer` keeps running against deleted objects. `simulator/test_ui.c` opens, backgrounds and closes every registered app repeatedly and fails if a screen or timer is left behind; [Hot Reload](Hot-Reload.md) also refuses to unload code a timer still points into.
- **`destroy` can run while paused**, so code that stops a timer in both `pause` and `destroy` must tolerate it being stopped already (see `face.c`'s `stop_timer`).
- **Apps don't call each other.** They share data through the [store](Storage.md); later, events.

## Adding an app

1. Create `ui/apps/<id>/<id>.c`:

   ```c
   #include "solis_app.h"

   static void create(lv_obj_t *screen)
   {
       lv_obj_t *label = lv_label_create(screen);
       lv_label_set_text(label, "Hello");
       lv_obj_center(label);
   }

   const solis_app_t hello_app = {
       .id = "hello",
       .name = "Hello",
       .icon = SOLIS_ICON_HOUSE,   /* any Phosphor icon, see Icons */
       .color = 0x30D158,
       .create = create,
   };
   ```

2. Add the file to `SOLIS_UI_SRCS` in `ui/CMakeLists.txt`.
3. Declare it with `extern` in `ui/apps/apps.c` and add it to `solis_apps[]`.

The icon needs nothing else: using its name is enough for it to be built in (see [Icons](Icons.md)).

## The apps today

| App | Shows | Worth reading for |
| --- | --- | --- |
| **Face** (`ui/apps/face/`) | Eyes that follow the motion sensor; mood from Counter's count | Springs, model/drawing split, reading another app's data, pausing timers. See [Springs and the Face App](Springs-and-Face.md) |
| **Counter** (`ui/apps/counter/`) | A tap counter with reset | Saving and loading in the [store](Storage.md), the `button` hook, [logging](Logging.md) |
| **About** (`ui/apps/about/`) | Platform, LVGL version, app count, uptime | The smallest app with a `destroy` that matters (its timer) |
| **Settings** (`ui/apps/settings/`) | After ESP-Brookesia's Settings app: My device (version, network name and addresses, memory, battery); Wi-Fi (on/off, nearby networks, joining with a password on an on-screen keyboard or from a phone's browser through the setup hotspot, the saved network, forget); Sound (volume, mute, test chime); Display & brightness (and **Raise to wake** and **Tap to wake**); Battery, after the iPhone's (the charge now, the time left, the last charge and how long ago it was, the level and usage per hour across the last 8 hours, tapping or sliding across the bars for their time and value, **Battery percentage** in the status bar, **Low Power Mode**, and **Auto-lock**, the screen timeout); General, with [Date & Time](Date-and-Time.md) (24-hour time, and the clock and time zone set automatically or by hand). A page whose hardware is missing shows as unavailable | Pages inside one app with the `back` hook, cards and rows, a slider that applies while dragging and saves on release. Its values live in `solis_settings.h` (see [Storage](Storage.md#system-settings)) |
