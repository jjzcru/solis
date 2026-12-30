#pragma once

#include <stdbool.h>

/* Sets up Wi-Fi (off until the UI turns it on). Needs NVS, for the radio's
 * calibration. False if Wi-Fi can't be used. */
bool wifi_init(void);

/* For the status bar: -1 off, 0 not connected, 1..3 signal bars. */
int wifi_signal_bars(void);
