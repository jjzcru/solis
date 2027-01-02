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

## Adding a page to Settings

Settings is put together from pages, and pages from blocks. A page is one `settings_page_t` (`ui/apps/settings/settings_page.h`): its name, icon and colour, its parent, a function that builds it, and, if needed, the value its row shows. The header, the back button, scrolling and redrawing come with it, and a menu is a list of pages.

```c
/* page_sound.c */
static void build(lv_obj_t *column)
{
    lv_obj_t *c = ui_card(column);
    ui_switch_row(c, SOLIS_ICON_BELL, 0xFF9F0A, "Alerts", alerts_on(), on_alerts);
    ui_note(column, "What this does, in a sentence.");
}

const settings_page_t settings_alerts_page = {
    .name = "Alerts",
    .icon = SOLIS_ICON_BELL,
    .color = 0xFF9F0A,
    .parent = &settings_home_page,
    .build = build,
};
```

1. Define it in a `page_*.c` (a new file goes in `ui/CMakeLists.txt`), from the blocks in `settings_ui.h`: captions, cards, notes, rows, switches, sliders, bars, options to choose from, actions.
2. Declare it at the end of `settings_page.h`.
3. Add it to its parent's list: `page_home.c` for the menu, `page_general.c` for General.

To ask for a time of day, call `settings_pick_time()`: it opens a page with wheels and comes back.

If what it shows can change by itself, `describe` writes that as text, and the page is built again when the text changes. `update` is for what moves without a redraw, such as the Wi-Fi signal.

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
| **Settings** (`ui/apps/settings/`) | After ESP-Brookesia's Settings app, grouped as on an iPhone. **Airplane Mode** (turns Wi-Fi off, and back on after it), **Wi-Fi** (nearby networks, joining with a password on an on-screen keyboard or from a phone's browser through the setup hotspot, the signal of the network in use, the saved networks and which are joined by themselves; see [Wi-Fi](Wi-Fi-and-Sound.md)), **Bluetooth** (unavailable: the firmware doesn't use it yet) and **Battery** (see [Battery and Power](Battery-and-Power.md)). **General**: About ([the watch's name](Wi-Fi-and-Sound.md#the-watchs-name), version, network name and addresses, memory, battery), [Software Update](Updates.md), Storage (the flash: firmware, saved values, and what's unused), [Date & Time](Date-and-Time.md), Language & Region (English only for now; "31 Dec" or "Dec 31"), and [Transfer or Reset](Storage.md#starting-again). **Appearance** (light, dark, or [automatic](Launcher.md) by the time of day, for Settings and the launcher), **Action Button** (what holding BOOT does), **Display & Brightness** (and **Raise to wake** and **Tap to wake**). **Sound** (volume, mute, test chime, charging sound) and **[Do Not Disturb](Battery-and-Power.md#do-not-disturb)**. A page whose hardware is missing shows as unavailable | Pages inside one app with the `back` hook, cards and rows, a slider that applies while dragging and saves on release. Its values live in `solis_settings.h` (see [Storage](Storage.md#system-settings)) |
