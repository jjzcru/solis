# Storage

`ui/include/solis_store.h` is a key-value store that survives closing an app and rebooting, and that apps share.

```c
#include "solis_store.h"

/* Counter, when it goes to the background or closes: */
solis_store_set_i32("counter", "taps", taps);

/* Counter, when it opens; or any other app (Face reads it): */
int32_t taps;
if (!solis_store_get_i32("counter", "taps", &taps)) {
    taps = 0;   /* never saved; the output is left alone on failure */
}
```

| Function | |
| --- | --- |
| `solis_store_get_i32` / `set_i32` | Integers |
| `solis_store_get_str` / `set_str` | Strings; `get` fails if the buffer is too small |
| `solis_store_get_blob` / `set_blob` | Bytes, for small structs; `size` is the buffer's size in, the stored size out |
| `solis_store_erase` | Removes a key; true if it's gone, including if it never existed |
| `solis_store_erase_ns` | Removes a whole namespace, but for the keys named |
| `solis_store_erase_all` | Removes everything, in every namespace |

## Rules

- **Namespaces.** Each app writes under its own namespace, named after its `id`; any app can read any namespace. `SOLIS_STORE_SHARED` (`"shared"`) is for values no single app owns. Writing is restricted by convention, not by code.
- **Names** are at most 15 characters (NVS's limit), and **a key keeps the type** it was first saved with; reading or writing it as another type fails.
- **Version your blobs.** Put a version number in a stored struct, so a later layout can recognise old saves.
- **Save when something meaningful happens**, not on every change: flash wears with writes. Apps save in `pause` (so other apps see the latest value as soon as it's hidden) and `destroy`. The cost: if power is lost while an app is open, changes since it was last hidden are lost. Something that must never be lost can save immediately.

## On the board

NVS, ESP-IDF's key-value store, in the `nvs` partition (24 KB, room for several hundred small values), in `firmware/main/store.c`.

- `store_init()` mounts it at the start of `app_main`, before the UI, because apps load their state in `create`.
- NVS spreads writes across the partition to even out wear, and a write either completes or doesn't happen.
- If the partition is full or was written by a newer NVS format, it's erased rather than left unusable (with a warning in the log).
- Values survive a reset: checked on the board with a boot counter.

## In the simulator

`simulator/store.c` keeps a table in memory and saves it to `<build>/solis-store.txt` after every change, through a temporary file and a rename so a crash never leaves half a file. It follows NVS's rules. The file is plain text (`namespace`, `key`, type, value; bytes in hex), so you can read, edit or delete it. Both `solis_sim` and `solis_sim_hot` use it, and it survives [hot reloads](Hot-Reload.md) because it's host code. Tests use memory only (`sim_store_open(NULL)`).

## System settings

`ui/include/solis_settings.h` holds the settings the Settings app changes, in the `settings` namespace:

| Setting | Key | Default |
| --- | --- | --- |
| Brightness, 1–100 % | `settings`/`brightness` (integer) | 70 |
| Time zone, a POSIX TZ string | `settings`/`tz` (string) | `UTC0` |
| The time zone's city, if it was chosen by city or found (`America/Panama`) | `settings`/`tz_city` (string) | none |
| Time zone set automatically | `settings`/`tz_auto` (integer, 0 or 1) | 0 |
| Clock set automatically | `settings`/`time_auto` (integer, 0 or 1) | 1 |
| 24-hour time | `settings`/`h24` (integer, 0 or 1) | 1 |
| Month before the day in dates | `settings`/`month_first` (integer, 0 or 1) | 0 |
| Airplane Mode, and whether Wi-Fi comes back after it | `settings`/`airplane`, `settings`/`air_wifi` (integers, 0 or 1) | 0 |
| Light appearance | `settings`/`light` (integer, 0 or 1); in Automatic, the last one shown | 0 |
| Automatic appearance, and when it's light: from × 1440 + to, in minutes since midnight | `settings`/`light_auto` (integer, 0 or 1), `settings`/`light_times` (integer) | 0, 7:00 to 19:00 |
| What holding BOOT does: `none`, `mute`, `dnd`, `low_power`, `airplane`, or `app:` and an app's id | `settings`/`action` (string) | `none` |
| Screen timeout, seconds (0 never) | `settings`/`timeout` (integer) | 30 |
| Raise to wake | `settings`/`raise` (integer, 0 or 1) | 1 |
| Tap to wake | `settings`/`tap` (integer, 0 or 1) | 1 |
| Battery percentage in the status bar | `settings`/`batt_pct` (integer, 0 or 1) | 0 |
| Low Power Mode | `settings`/`low_power` (integer, 0 or 1) | 0 |
| Volume, 0–100 % | `settings`/`volume` (integer) | 60 |
| Muted | `settings`/`mute` (integer, 0 or 1) | 0 |
| The watch's name | `settings`/`name` (string, up to 27 bytes) | `Solis` |
| Charging sound | `settings`/`charge_snd` (integer, 0 or 1) | 1 |
| Do Not Disturb, turned on by hand | `settings`/`dnd` (integer, 0 or 1) | 0 |
| Do Not Disturb every day, and when: from × 1440 + to, in minutes since midnight | `settings`/`dnd_daily` (integer, 0 or 1), `settings`/`dnd_times` (integer) | 0, 22:00 to 07:00 |
| Wi-Fi on | `settings`/`wifi_on` (integer, 0 or 1) | 0 |
| The saved networks, up to 10 | `settings`/`wifi_nets` (a blob, [`solis_networks.h`](Wi-Fi-and-Sound.md#moving-between-networks): version 1, as in 1.2.0, or 2 once a network's Auto-join is off; `wifi_ssid` and `wifi_pass` from older versions are moved into it) | none |

`solis_settings_apply()` loads and applies them at startup, from `solis_ui_init()`, before anything is drawn. `solis_settings_set_brightness(percent, save)` applies at once and saves only when asked: the Display page's slider applies while dragging and saves on release. `solis_settings_set_time_zone(index)` picks from `solis_time_zones[]` (ESP-Brookesia's list plus London, US Central and Panama) and saves; `solis_settings_set_city(name)` takes any city in `solis_cities.h`. Volume works like brightness; muting keeps the volume to come back to.

Wi-Fi keeps the networks it has joined, whether typed on the watch or sent from a phone through the setup hotspot (Settings → Wi-Fi → Set up from phone), and moves between them by itself: see [Wi-Fi](Wi-Fi-and-Sound.md#moving-between-networks). Like ESP-Brookesia, a network is saved only after joining it succeeds, so a mistyped password never replaces a working one. The passwords are stored as plain text in NVS, as ESP-IDF itself does unless NVS encryption is turned on.

## Starting again

Settings → General → **Transfer or Reset** (`ui/apps/settings/page_reset.c`). Each asks first, on a page that says what will be lost; for the first 0.6 s that page doesn't take an answer, so a double tap on the row isn't one.

| | Erases | Keeps |
| --- | --- | --- |
| Restart | Nothing | |
| Reset Settings | The `settings` namespace, and `updates`/`auto` | The saved networks and whether Wi-Fi is on; the apps' data; the battery history; the trusted Mac's key |
| Forget All Networks | `settings`/`wifi_nets`, and leaves the network in use | Everything else. Wi-Fi stays on |
| Erase Everything | The whole store, the trusted Mac's key (`updates`/`mac_key`) included; then it restarts | The firmware |

- **A new setting is reset by itself**, as long as it's saved under `settings`. One to be kept goes in the list in `solis_settings_reset()`.
- **The Mac's key can come back.** A firmware built on your Mac carries the public half, and saves it again when it starts. So after Erase Everything a watch flashed from a Mac trusts that Mac still; one running a release from GitHub trusts none. See [Updates](Updates.md#where-the-key-lives).
- **Erased and gone aren't the same.** NVS marks a value as erased and reuses its place later, so after Forget All Networks someone with a cable might still read old passwords from the flash. Erase Everything wipes the whole partition.

Nothing may save between erasing and restarting, or it would survive: `solis_settings_erase_everything()` does both in one go.

## Battery history

`ui/battery/solis_battery.c` keeps what Settings → Battery shows, in the `battery` namespace: `history` (a blob: the last 8 hours in quarters of an hour, saved every 15 minutes), `charge` (a blob: the last charge, saved when the cable comes out) and `from` (an integer: the level a charge under way started at, so a restart doesn't lose it).

The board's clock doesn't survive a power cut, so time is counted from startup and the history is saved with the real time. After a restart it's put back, leaving a gap for the time off, once SNTP sets the clock. Without Wi-Fi the chart starts empty after a restart.

## Larger data

History and logs belong in a filesystem partition (LittleFS) or a time-series store (FlashDB), not NVS. Neither exists yet; there's 23 MB of unused flash for them (see [Board and Firmware](Board-and-Firmware.md)).
