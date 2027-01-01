#pragma once

#include <stdbool.h>

/* Sets up Wi-Fi (off until the UI turns it on). Needs NVS, for the radio's
 * calibration. False if Wi-Fi can't be used. */
bool wifi_init(void);

/* For the status bar: -1 off, 0 not connected, 1..3 signal bars. */
int wifi_signal_bars(void);

/* With the screen off: stays joined, but wakes the radio for the router about
 * once a second instead of several times. What's sent to the watch meanwhile
 * waits at the router, so it arrives up to a second late. */
void wifi_listen_less(bool less);

/* Whether SNTP sets the clock while there's Wi-Fi. */
void wifi_set_time_auto(bool on);
