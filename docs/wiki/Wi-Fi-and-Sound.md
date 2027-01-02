# Wi-Fi and Sound

Both live in the Settings app (Settings → Wi-Fi, Settings → Sound), after ESP-Brookesia's. Their values are system settings (see [Storage](Storage.md#system-settings)); the hardware sits behind the platform seam (see [Architecture](Architecture.md)).

## Wi-Fi

The watch joins one network at a time, as a station, and remembers the **networks it has joined**, up to 10.

| On the watch | What happens |
| --- | --- |
| Wi-Fi switch | On starts a scan and joins the last network used; the setting is saved, so it comes back on after a reboot |
| A secured network | Opens the password page: an on-screen keyboard. Wrong or too-short passwords say so |
| An open network | Joins straight away |
| Signal | The strength of the network in use, in words, dBm and a bar, kept up to date |
| Saved networks | Every network remembered, and which are in range; each can be joined or forgotten |
| Auto-join | On each saved network's page, on at first. Off, the watch never joins that one by itself; choosing it still works |
| Disconnect | Leaves the network and keeps it saved; the watch stays off Wi-Fi until you join one |
| Forget this network | Erases it; if it's in use, the watch leaves it and looks for another saved one |
| Set up from phone | The setup hotspot, below |

A network is **saved only after joining it succeeds**, as in ESP-Brookesia, so a mistyped password never replaces a working one. Once joined, **SNTP** sets the clock from `pool.ntp.org`, and the time zone from Settings turns it into local time; both can be set by hand instead, and the time zone can be found over Wi-Fi too (see [Date and Time](Date-and-Time.md)). The status bar shows signal bars (three above −60 dBm, two above −70, else one).

How it fits together:

- `firmware/main/wifi.c` runs ESP-IDF's Wi-Fi. Its events (scan done, connected, got an address, disconnected) arrive on ESP-IDF's event task; the handlers only update a little state under a lock. The UI **polls** that state (`solis_platform_wifi_state`, `_networks`, `_scanning`), so no Wi-Fi callback ever runs on the UI's task.
- A join retries three times, then reports `SOLIS_WIFI_FAILED`; only once if the network isn't there at all. A lost connection is rejoined the same way.
- Joining drops a scan under way, as the radio can't start one during the other.
- After that, `solis_settings.c` looks for a saved network; see below.
- A scan asked for during a join waits for the join to end (the radio can't do both).
- ESP-IDF's own credential storage is off (`WIFI_STORAGE_RAM`); `solis_settings.c` keeps the networks in the store, as plain text in NVS, as ESP-IDF itself does unless NVS encryption is on.

### Moving between networks

As on an iPhone, the watch remembers the networks it has joined (up to 10; then the one unused for longest makes room) and moves between them by itself:

1. At startup, or when Wi-Fi is turned on, it joins the last one used.
2. If that fails, or a connection is lost and doesn't come back, it searches and joins the **strongest saved network in range**. If that one refuses, it tries the next.
3. With none in range it searches again after 15 seconds, then twice as long each time, up to every 2 minutes. Turning the screen on searches at once.

It stays on a network that works, even if a stronger saved one is near. Networks are recognised by name (SSID); an open network that has the name of a saved one with a password is left alone, as it may be an impostor. It doesn't look after Disconnect, while the setup hotspot is open, or for 5 seconds after a join you asked for fails, so there's time to correct the password.

A network whose **Auto-join** is off is left out of all of this, even as the last one used: it's joined only by tapping it. While it's in use the watch stays on it, and if the connection drops for a moment the join's own retries still bring it back; once they give up, it isn't tried again. Turning the switch on while not connected searches at once. With Auto-join off for every network, the watch doesn't search at all.

The list and how it's stored are in `ui/settings/solis_networks.c`. What 1.2.0 stored loads with Auto-join on for all. The new format is written only once a switch is off: until then, going back to 1.2.0 finds its networks; after, it finds none and they have to be joined again.

`look_tick` in `ui/settings/solis_settings.c` does this. In tests, `sim_wifi_network()` takes a network out of range and `sim_wifi_signal()` changes its strength.

### The watch's name

Settings → General → About → **Name**: "Solis" until it's changed. The setup hotspot is called after it, followed by `-` and the last two bytes of its MAC address, so two watches with the same name still have different networks.

Wi-Fi allows a network's name 32 bytes. The ending takes 5, so the watch's name has up to 27, and the keyboard stops there. Spaces around it are dropped, and an empty name is "Solis" again. The rules, and the text of the QR code (where `;`, `,`, `:`, `"` and `\` have to be escaped), are in `ui/settings/solis_name.c`.

### Set up from phone

Wi-Fi passwords are often too long to type on a 1.75" keyboard. **Set up from phone** opens a *setup hotspot*: the watch's own Wi-Fi network, alongside its normal connection, where a phone's browser shows a page to choose the network.

1. The watch shows a QR code, the hotspot's name ([the watch's](#the-watchs-name) and the last two bytes of its MAC address, e.g. `Solis-416D`) and a password, new each time.
2. The phone's camera reads the QR code and joins. The setup page opens by itself; if not, open `http://192.168.4.1`.
3. Choose the network and type the password on the phone. The page and the watch show the result.
4. The network goes through the same join as the keyboard, so it's saved only if joining works. After a wrong password the hotspot stays open for another try.

The hotspot closes **5 seconds after a successful join** (so the page can show it), when you leave its page or the app, after **5 minutes** without a submission, or when Wi-Fi is turned off.

Why the page opens by itself: it's a *captive portal*, made of three parts.

| Part | Where | What it does |
| --- | --- | --- |
| DHCP option 114 | `portal.c` (`ESP_NETIF_CAPTIVEPORTAL_URI`) | Tells joining phones the page's address (RFC 8910) |
| A DNS server that answers every name with the watch | `dns_server.c`, from ESP-IDF's captive portal example | A phone's connectivity check (`captive.apple.com`, `connectivitycheck.gstatic.com`) reaches the watch |
| A redirect for unknown paths | `ui/portal/solis_portal.c` | That check gets `303 See Other` to `/`, with a body (iOS needs one), so the phone shows the page |

**The page** is `ui/portal/page.html`, styled after iOS Settings: a large title, inset grouped lists, a sheet with Cancel and Join for the password, the system font and colours, light and dark mode, Apple's spinner, and Phosphor icons (the same ones the watch shows). It's responsive from a 320 px phone to a desktop window (the column stops at 600 px) and respects notches and home indicators (`env(safe-area-inset-*)`).

- **Edit the HTML file directly.** `ui/portal/embed.cmake` turns it into a C array (`solis_portal_page`) for both the firmware and the simulator, and re-embeds it when it changes.
- **It must be self-contained**: the phone has no internet while it's on the hotspot, so no fonts, scripts or images from elsewhere.
- **Icons** live inside it, between the `phosphor:begin` and `phosphor:end` markers. To change them, edit the list in `tools/icons/portal_sprite.py` and run `python3 tools/icons/portal_sprite.py`.
- Try it in the simulator: Settings → Wi-Fi → Set up from phone, then open http://localhost:8080 (a phone-sized browser window, or your browser's device mode).

The routes are in `ui/portal/solis_portal.c`, shared by the board and the simulator:

| Route | Does |
| --- | --- |
| `GET /` | The page |
| `GET /networks` | `{"scanning":false,"networks":[{"ssid":"…","rssi":-50,"secure":true}]}` |
| `POST /scan` | Starts a scan |
| `POST /join` | `ssid=…&password=…`, form-encoded. `400` with a reason for a missing network or a password that isn't 8 to 63 characters |
| `GET /status` | `{"state":"connecting","ssid":"…"}`; states are `off`, `idle`, `connecting`, `connected`, `failed` |

Safety: the hotspot's WPA2 password is random and shown only on the watch, so only someone holding it can join. Network names come from anyone nearby, so the page inserts them with `textContent`, never as HTML, and the JSON escapes them. The page is plain HTTP, inside that WPA2 network.

The page is built into the platforms (firmware's `main` component, the simulator's executables), not into the UI library: the servers use it, and the hot-reloaded UI library can't provide code to the simulator that loads it.

### In the simulator

Four pretend networks, so the whole flow works on the Mac:

| Network | Signal | Password |
| --- | --- | --- |
| Solis Home | strong | `solis1234` |
| Cafe Libre | good | none (open) |
| Neighbour 5G | weak | refuses every password |
| Office Guest | weak | refuses every password |

A scan takes 1.2 s and a join 1 s, on LVGL's clock. Set up from phone serves the same page on **http://localhost:8080** (open it in a browser); tests call `sim_portal_request()` instead of a socket. If the port is taken (another simulator running), the page isn't served but everything else works.

## Sound

The Sound page has **volume** (applies while dragging; on release it saves and plays the chime at the new level), **mute** (keeps the volume to come back to), **Play test sound**, and **Charging sound**: whether the chime plays when the cable goes in. It's on by default; off, the charging screen comes at once, as when muted.

- `firmware/main/sound.c`: the ES8311 codec and amplifier through the BSP (`bsp_audio_codec_speaker_init`, then `esp_codec_dev`). Sounds are worked out once, at startup, and play on their own task, ahead of drawing: worked out as they played, they broke up during animations. The codec is opened for each sound and closed after, so the amplifier is off (silent, and not drawing power) in between.
- `ui/include/solis_chime.h`: the sounds' samples: the test chime (A5 and E6, struck) and the charging chime (E5 and B5, swelling into one soft sound), which plays when the cable goes in. To change one, edit its line in the table there. Shared by the board and the simulator so both sound the same.
- Simulator: the Mac's speakers through SDL when there's a window; tests count the sounds instead (`sim_sounds_played()`, `sim_last_sound()`, `sim_volume()`).

The microphones (ES7210) aren't used yet.

## Troubleshooting

See [Troubleshooting](Troubleshooting.md) for the phone setup page not opening by itself, and the page pausing while the watch joins.
