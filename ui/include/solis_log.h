#pragma once

/*
 * Logging, from any code in ui/:
 *
 *   SOLIS_LOGI("counter", "taps = %d", (int)taps);
 *
 * prints, with a timestamp in milliseconds since boot:
 *
 *   I (12345) counter: taps = 7
 *
 * Board: through ESP-IDF's logging, out of the USB-C port. See it with
 * `idf.py -p /dev/cu.usbmodem* monitor`, or the "Firmware: monitor" task in VS Code.
 * Simulator: in the terminal running it.
 *
 * Levels, most to least important: E (error), W (warning), I (info), D (debug).
 * The board shows I and above by default; D needs CONFIG_LOG_DEFAULT_LEVEL raised.
 *
 * A log line takes about a millisecond on the board, so don't log every frame:
 * log what happened (a tap, a save), not what's happening (each animation step).
 */

typedef enum {
    SOLIS_LOG_ERROR,
    SOLIS_LOG_WARN,
    SOLIS_LOG_INFO,
    SOLIS_LOG_DEBUG,
} solis_log_level_t;

void solis_log(solis_log_level_t level, const char *tag, const char *format,
               ...) __attribute__((format(printf, 3, 4)));

#define SOLIS_LOGE(tag, ...) solis_log(SOLIS_LOG_ERROR, tag, __VA_ARGS__)
#define SOLIS_LOGW(tag, ...) solis_log(SOLIS_LOG_WARN, tag, __VA_ARGS__)
#define SOLIS_LOGI(tag, ...) solis_log(SOLIS_LOG_INFO, tag, __VA_ARGS__)
#define SOLIS_LOGD(tag, ...) solis_log(SOLIS_LOG_DEBUG, tag, __VA_ARGS__)
