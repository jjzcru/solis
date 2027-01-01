# Project Structure

```
solis/
├── .env.example                copy to .env for your own build settings (SOLIS_DEBUG)
├── solis.json                  the project's name and version, read by both builds
├── CMakeLists.txt              host build from the root: the simulator and its tests
├── ui/                         the shared UI, built for every host
│   ├── CMakeLists.txt          SOLIS_UI_SRCS, icon generation, ESP-IDF or plain CMake
│   ├── idf_component.yml       LVGL 9.5.0 for the firmware build
│   ├── include/
│   │   ├── solis_platform.h    the seam: status, memory, motion
│   │   ├── solis_store.h       key-value storage
│   │   ├── solis_log.h         logging
│   │   ├── solis_ui.h          init, deinit, buttons; screen size
│   │   ├── solis_launcher.h    the launcher's API
│   │   ├── solis_app.h         the app interface and the registry
│   │   ├── solis_spring.h      damped springs for animation (header only)
│   │   ├── solis_battery.h     battery level and usage over 8 hours, and the last charge
│   │   ├── solis_battery_alert.h the low battery alert
│   │   ├── solis_settings.h    system settings: brightness, screen timeout, time zone, sound, Wi-Fi
│   │   ├── solis_screen.h      the screen off and on, like locking a phone
│   │   └── solis_chime.h       the chime's samples, shared by board and simulator
│   ├── solis_ui.c              entry points: applies settings, starts the launcher
│   ├── settings/solis_settings.c
│   ├── battery/solis_battery.c, solis_battery_alert.c
│   ├── screen/solis_screen.c
│   ├── portal/                 the phone setup page: page.html (the source), embed.cmake (into C),
│   │                           solis_portal.c (its routes); built by the platforms, not into the UI library
│   ├── launcher/
│   │   ├── launcher.c          running apps, which view is showing, transitions, buttons
│   │   ├── launcher_home.c     status bar and pages of app icons
│   │   ├── launcher_recents.c  cards for running apps
│   │   ├── launcher_gesture.c  edge swipes on the top layer
│   │   └── launcher_internal.h shared between those files only
│   └── apps/
│       ├── apps.c              the registry: which apps exist, in launcher order
│       ├── face/face.c         draws the face
│       ├── face/face_model.c   the face's behaviour: springs driven by motion (plain C)
│       ├── counter/counter.c   taps, saved in the store; also counts BOOT presses
│       ├── about/about.c
│       └── settings/settings_app.c  after ESP-Brookesia's Settings app
├── simulator/                  the Mac host
│   ├── CMakeLists.txt          solis_sim, solis_sim_hot, the tests
│   ├── main.c                  window, options, main loop, the B key
│   ├── hot_reload.h            loading and reloading ui/ as a library
│   ├── sim_host.h              what platform.c needs from the computer: keyboard, speakers
│   ├── host_sdl.c              … through SDL, for the simulators with a window
│   ├── host_headless.c         … none, for the tests
│   ├── platform.c              the seam with stand-ins; keyboard as motion; logging
│   ├── store.c                 solis_store.h in a text file
│   ├── sim_platform.h          lets tests set the stand-ins
│   ├── test_ui.c, test_face.c, test_store.c
│   └── lv_conf.h               LVGL configuration for the simulator
├── firmware/                   the ESP-IDF project for the board
│   ├── CMakeLists.txt          adds ../ui as a component
│   ├── main/main.c             app_main; status, memory, motion, buttons, logging
│   ├── main/store.c, store.h   solis_store.h on NVS
│   ├── main/power.c, power.h   the AXP2101: battery level and charging (read-only)
│   ├── main/wifi.c, wifi.h     Wi-Fi as a station, and SNTP
│   ├── main/sound.c, sound.h   the speaker
│   ├── main/portal.c, portal.h the setup hotspot and web server
│   ├── main/dns_server.c, .h   from ESP-IDF's captive portal example: every name leads to the watch
│   ├── main/idf_component.yml  the Waveshare BSP, qmi8658 driver, button component
│   ├── sdkconfig.defaults      chip, flash, PSRAM, LVGL options
│   ├── sdkconfig.debug         added for debug builds
│   ├── partitions.csv
│   └── .clangd                 lets clangd read the firmware's compile commands
├── tools/
│   ├── dev/sim.sh, fw.sh       the tasks every editor runs
│   ├── version.cmake           reads the version from solis.json
│   └── icons/                  generates the icon fonts from Phosphor (Node.js), and the setup page's
│                               icons (portal_sprite.py)
├── docs/wiki/                  this wiki (published by .github/workflows/wiki.yml)
├── .github/workflows/          the tests, and the wiki sync
├── .vscode/                    VS Code tasks, debug configs, IntelliSense
└── .zed/                       Zed tasks, debug configs, clangd settings
```

Generated and ignored: `build/` (root), `simulator/build*/`, `.env`, `firmware/build/`, `firmware/build-debug/`, `firmware/sdkconfig`, `firmware/managed_components/`, `tools/icons/node_modules/`.

## Where a change goes

| You want to… | Change |
| --- | --- |
| Add an app | `ui/apps/<id>/<id>.c`, `SOLIS_UI_SRCS` in `ui/CMakeLists.txt`, `ui/apps/apps.c`. See [Apps](Apps.md) |
| Give the UI access to hardware or the OS | The seam header, `firmware/main/` (real), `simulator/platform.c` (stand-in). See [Architecture](Architecture.md#the-platform-seam) |
| Save data, or read another app's | `solis_store.h`. See [Storage](Storage.md) |
| Animate something physically | `solis_spring.h`. See [Springs and the Face App](Springs-and-Face.md) |
| Use an icon | `SOLIS_ICON_<NAME>` with a `solis_icons_<size>` font; nothing to register. See [Icons](Icons.md) |
| Change the phone setup page | Edit `ui/portal/page.html`; it's embedded on the next build. See [Wi-Fi and Sound](Wi-Fi-and-Sound.md#set-up-from-phone) |
| Add an icon size | `SOLIS_ICON_SIZES` in `ui/CMakeLists.txt` |
| Change how navigation works | `ui/launcher/launcher.c` (state), `launcher_gesture.c` (input) |
| Change how home or recents look | `ui/launcher/launcher_home.c`, `launcher_recents.c` |
| Change an LVGL option or font | `firmware/sdkconfig.defaults` **and** `simulator/lv_conf.h`, kept in step; then delete `firmware/sdkconfig` |
| Change the LVGL version | `ui/idf_component.yml` **and** the tag in `simulator/CMakeLists.txt` |
| Change the version | `solis.json` |
| Add a task | `tools/dev/sim.sh` or `fw.sh`, then a line in `.vscode/tasks.json` and `.zed/tasks.json` |
| Change the docs | `docs/wiki/`. See [Contributing](Contributing.md) |
