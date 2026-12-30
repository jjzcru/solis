# Logging

Any code in `ui/` can log through `ui/include/solis_log.h`:

```c
#include "solis_log.h"

#define TAG "counter"
SOLIS_LOGI(TAG, "tap: %d", (int)taps);   /* also SOLIS_LOGE, SOLIS_LOGW, SOLIS_LOGD */
```

prints

```
I (12345) counter: tap: 7
```

the level, milliseconds since start, the tag and the message.

| Macro | Level | Colour |
| --- | --- | --- |
| `SOLIS_LOGE` | Error | Red |
| `SOLIS_LOGW` | Warning | Yellow |
| `SOLIS_LOGI` | Info | Green |
| `SOLIS_LOGD` | Debug | Plain; hidden on the board unless the log level is raised in `menuconfig` |

## Where it shows

- **Board:** `solis_log()` formats the message and passes it to ESP-IDF's `ESP_LOGx`, so it gets the standard format, colours and level filtering, out of the USB-C port. Watch it with `tools/dev/fw.sh monitor` or the **Firmware: monitor** task; exit with `Ctrl+]`. Close the monitor before flashing: only one program can hold the port.
- **Simulator:** printed to stderr, in the same format, in the terminal running the simulator (and in the test output).

## Guidelines

- **Log events, not frames.** A log line takes about a millisecond on the board; logging inside a 60 Hz timer would slow the animation and flood the terminal. Log a tap, a save, an error.
- Use a `TAG` per app or module, so you can tell lines apart and filter them.
- Firmware code in `firmware/main/` can use `ESP_LOGI` directly; `ui/` can't, because it also builds for the simulator.

Counter is the example: it logs loads and saves (`loaded 5 taps`, `saved 6 taps`, or an error), taps, resets and BOOT presses.
