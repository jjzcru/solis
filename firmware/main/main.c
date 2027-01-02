#include <stdarg.h>
#include <stdio.h>
#include <sys/time.h>
#include <time.h>

#include "bsp/esp-bsp.h"
#include "esp_flash.h"
#include "esp_image_format.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "nvs.h"
#include "esp_err.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_pm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "button_gpio.h"
#include "iot_button.h"
#include "qmi8658.h"

#include "esp_timer.h"
#include "clock_chip.h"
#include "power.h"
#include "sound.h"
#include "update.h"
#include "wifi.h"
#include "solis_log.h"
#include "solis_platform.h"
#include "solis_ui.h"
#include "store.h"

/* solis_log.h: format the message, then hand it to ESP-IDF's logging, which adds
 * the level letter, timestamp and colour, and applies the log level settings. */
void solis_log(solis_log_level_t level, const char *tag, const char *format,
               ...)
{
    char message[256];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof message, format, args);
    va_end(args);

    switch (level) {
    case SOLIS_LOG_ERROR:
        ESP_LOGE(tag, "%s", message);
        break;
    case SOLIS_LOG_WARN:
        ESP_LOGW(tag, "%s", message);
        break;
    case SOLIS_LOG_INFO:
        ESP_LOGI(tag, "%s", message);
        break;
    case SOLIS_LOG_DEBUG:
        ESP_LOGD(tag, "%s", message);
        break;
    }
}

const char *solis_platform_name(void)
{
    return "ESP32-S3";
}

const char *solis_platform_version(void)
{
    /* ESP-IDF fills this from `git describe` of the project at build time. */
    return esp_app_get_description()->version;
}

static int brightness_percent = 70;
static bool screen_on = true;

void solis_platform_set_brightness(int percent)
{
    brightness_percent = percent < 1 ? 1 : percent > 100 ? 100 : percent;
    if (screen_on) { /* while off, remembered for when it comes back */
        bsp_display_brightness_set(brightness_percent);
    }
}

/* Saving power with the screen off. Held, this lock keeps the processor at full
 * speed; released, ESP-IDF drops it to SLOW_MHZ whenever nothing is running, and
 * back for work (Wi-Fi, a button). The chip never sleeps: that would stop the
 * touch panel and the buttons waking it as they're read today. */
#define FULL_MHZ CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ
#define SLOW_MHZ 40 /* the crystal's own speed: the lowest with Wi-Fi on */
static esp_pm_lock_handle_t full_speed;

static void power_saving_init(void)
{
    const esp_pm_config_t config = {.max_freq_mhz = FULL_MHZ,
                                    .min_freq_mhz = SLOW_MHZ,
                                    .light_sleep_enable = false};
    /* The lock first: there must be no moment at the slow speed in between. */
    esp_err_t err =
        esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "screen", &full_speed);
    if (err == ESP_OK) {
        err = esp_pm_lock_acquire(full_speed);
    }
    if (err == ESP_OK) {
        err = esp_pm_configure(&config);
    }
    if (err != ESP_OK) {
        ESP_LOGW("solis", "no power saving: %s", esp_err_to_name(err));
    }
}

void solis_platform_set_screen_on(bool on)
{
    if (on == screen_on) {
        return; /* the lock counts: each release must match an acquire */
    }
    screen_on = on;
    if (on && full_speed) {
        esp_pm_lock_acquire(full_speed);
    }
    bsp_display_brightness_set(on ? brightness_percent : 0);
    wifi_listen_less(!on);
    if (!on && full_speed) {
        esp_pm_lock_release(full_speed);
    }
}

void solis_platform_power_off(void)
{
    power_off();
}

void solis_platform_set_time_zone(const char *posix_tz)
{
    setenv("TZ", posix_tz, 1);
    tzset();
}

void solis_platform_set_time_auto(bool on)
{
    wifi_set_time_auto(on);
}

void solis_platform_set_clock(int64_t epoch)
{
    const struct timeval now = {.tv_sec = (time_t)epoch};
    settimeofday(&now, NULL);
    clock_chip_save();
}

bool solis_platform_clock(int64_t *epoch)
{
    /* It starts at 1970, until the clock chip (clock_chip.c; not every board has
     * one), SNTP (wifi.c) or the user sets it. */
    *epoch = time(NULL);
    return *epoch >= 1735689600; /* 2025-01-01 */
}

void solis_platform_status(solis_status_t *out)
{
    time_t now = time(NULL);
    struct tm local;
    localtime_r(&now, &local);
    int64_t epoch;
    out->time_valid = solis_platform_clock(&epoch);
    out->hour = local.tm_hour;
    out->minute = local.tm_min;
    /* The AXP2101, read at most twice a second: the status bar asks often, and each
     * read is three I2C transfers on the bus the touch panel shares. */
    static power_state_t power = {.percent = -1};
    static bool read_once;
    static int64_t read_at_us;
    int64_t now_us = esp_timer_get_time();
    if (!read_once || now_us - read_at_us >= 500000) {
        read_once = true;
        read_at_us = now_us;
        if (!power_read(&power)) {
            power = (power_state_t){.percent = -1};
        }
    }
    out->battery_percent = power.percent;
    out->charging = power.charging;
    out->plugged = power.usb_powered;
    out->wifi_level = wifi_signal_bars();
}

bool solis_platform_storage(solis_storage_t *out)
{
    *out = (solis_storage_t){0};
    const esp_partition_t *app = esp_ota_get_running_partition();
    uint32_t flash;
    if (!app || esp_flash_get_size(NULL, &flash) != ESP_OK) {
        return false;
    }
    /* Its length doesn't change while it runs, and reading it goes through the
     * whole image's headers. */
    static uint32_t image;
    if (!image) {
        const esp_partition_pos_t at = {.offset = app->address,
                                        .size = app->size};
        esp_image_metadata_t info;
        if (esp_image_get_metadata(&at, &info) == ESP_OK) {
            image = info.image_len;
        }
    }
    out->firmware = image / 1024;
    out->firmware_max = app->size / 1024;
    out->total = flash / 1024;
    const esp_partition_t *other = esp_ota_get_next_update_partition(NULL);
    out->updates = other && other != app ? other->size / 1024 : 0;
    const esp_partition_t *files = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "files");
    out->files = files ? files->size / 1024 : 0;
    nvs_stats_t nvs;
    if (nvs_get_stats(NULL, &nvs) == ESP_OK) { /* entries of 32 bytes */
        out->saved = (nvs.used_entries * 32 + 1023) / 1024;
        out->saved_max = nvs.total_entries * 32 / 1024;
    }
    return true;
}

bool solis_platform_memory(uint32_t *free_kb, uint32_t *total_kb)
{
    *free_kb = heap_caps_get_free_size(MALLOC_CAP_DEFAULT) / 1024;
    *total_kb = heap_caps_get_total_size(MALLOC_CAP_DEFAULT) / 1024;
    return true;
}

/* ---- motion: the QMI8658 on the board's I2C bus ---- */

static qmi8658_dev_t imu;
static bool imu_ready;
static float
    gyro_bias[3]; /* sensor axes, deg/s: what it reads while perfectly still */

/* Gyroscopes read a small rate even when still (about 13 deg/s on one axis on
 * this board), which would slowly drag the eyes. Average a moment of readings at
 * startup and subtract them, unless the watch was moving at the time. */
static void measure_gyro_bias(void)
{
    float sum[3] = {0}, lo[3] = {1e9f, 1e9f, 1e9f},
          hi[3] = {-1e9f, -1e9f, -1e9f};
    int n = 0;
    for (int i = 0; i < 40; i++) {
        qmi8658_data_t d;
        vTaskDelay(pdMS_TO_TICKS(5));
        if (qmi8658_read_sensor_data(&imu, &d) != ESP_OK) {
            continue;
        }
        float g[3] = {d.gyroX, d.gyroY, d.gyroZ};
        for (int k = 0; k < 3; k++) {
            sum[k] += g[k];
            lo[k] = g[k] < lo[k] ? g[k] : lo[k];
            hi[k] = g[k] > hi[k] ? g[k] : hi[k];
        }
        n++;
    }
    for (int k = 0; k < 3; k++) {
        if (n < 20 || hi[k] - lo[k] > 8.0f) {
            ESP_LOGW("solis", "watch moved while measuring the gyroscope "
                              "offset; not correcting it");
            return;
        }
    }
    for (int k = 0; k < 3; k++) {
        gyro_bias[k] = sum[k] / n;
    }
    ESP_LOGI("solis", "gyroscope offset: (%.1f, %.1f, %.1f) deg/s",
             gyro_bias[0], gyro_bias[1], gyro_bias[2]);
}

static void motion_init(void)
{
    i2c_master_bus_handle_t bus =
        bsp_i2c_get_handle(); /* shared with touch; set up by the BSP */
    /* Waveshare's own example uses the high address; try the low one too. */
    if (qmi8658_init(&imu, bus, QMI8658_ADDRESS_HIGH) != ESP_OK &&
        qmi8658_init(&imu, bus, QMI8658_ADDRESS_LOW) != ESP_OK) {
        ESP_LOGW("solis", "no motion sensor found");
        return;
    }
    /* init sets +-8 g and +-512 deg/s at 1 kHz. Like Waveshare's example, turn on
     * the sensor's low-pass filters (CTRL5), which smooths out vibration. */
    qmi8658_write_register(&imu, QMI8658_CTRL5, 0x03);
    vTaskDelay(pdMS_TO_TICKS(50)); /* first samples */
    measure_gyro_bias();
    imu_ready = true;
}

/* The sensor's axes, turned into the screen's (x right, y down, z out of the
 * screen). Measured on the board: lying face up, the sensor's Z reads +1 g, so
 * its z already points out of the screen. x and y are swapped on this board;
 * the signs below follow Waveshare's 04_Immersive_block example (screen x is
 * the sensor's -Y, screen y its -X). If tilting the right edge down sends the
 * Face app's pupils left, or the bottom edge down sends them up, flip that
 * axis's two signs (acceleration and rotation together). */
bool solis_platform_motion(solis_motion_t *out)
{
    qmi8658_data_t d;
    if (!imu_ready || qmi8658_read_sensor_data(&imu, &d) != ESP_OK) {
        return false;
    }
    /* The driver reports acceleration in mg and rotation in degrees per second. */
    out->ax = -d.accelY / 1000.0f;
    out->ay = -d.accelX / 1000.0f;
    out->az = d.accelZ / 1000.0f;
    out->gx = -(d.gyroY - gyro_bias[1]);
    out->gy = -(d.gyroX - gyro_bias[0]);
    out->gz = d.gyroZ - gyro_bias[2];
    return true;
}

/* ---- buttons ---- */

#define BOOT_BUTTON_GPIO                                                       \
    0 /* the side button labelled BOOT; also the strapping pin for download mode */

/* A press, packed into the pointer lv_async_call carries: button << 8 | press. */
static void deliver_press(void *packed)
{
    intptr_t value = (intptr_t)packed;
    solis_ui_button((solis_button_t)(value >> 8),
                    (solis_press_t)(value & 0xFF));
}

/* The button component calls back from the esp_timer task, whose stack is
 * small (3.5 KB). Handling the press there overflowed it as soon as the UI
 * rendered anything (going home snapshots the app). So only queue the press
 * here; LVGL delivers it from its own task, like every other UI event. */
static void send_press(solis_button_t button, solis_press_t press)
{
    static const char *const names[] = {"click", "double click", "long press"};
    ESP_LOGI("solis", "%s: %s", button == SOLIS_BUTTON_PWR ? "PWR" : "BOOT",
             names[press]);
    if (bsp_display_lock(100) == ESP_OK) {
        lv_async_call(deliver_press,
                      (void *)(intptr_t)((intptr_t)button << 8 | press));
        bsp_display_unlock();
    }
}

/* PWR, from the power driver's task: hand it over the same way. */
static void on_power_button(bool long_press)
{
    send_press(SOLIS_BUTTON_PWR,
               long_press ? SOLIS_PRESS_LONG : SOLIS_PRESS_CLICK);
}

static void on_click(void *button, void *data)
{
    (void)button;
    (void)data;
    send_press(SOLIS_BUTTON_BOOT, SOLIS_PRESS_CLICK);
}

static void on_double_click(void *button, void *data)
{
    (void)button;
    (void)data;
    send_press(SOLIS_BUTTON_BOOT, SOLIS_PRESS_DOUBLE);
}

static void on_long_press(void *button, void *data)
{
    (void)button;
    (void)data;
    send_press(SOLIS_BUTTON_BOOT, SOLIS_PRESS_LONG);
}

static void buttons_init(void)
{
    /* Defaults: a click is reported 180 ms after release if no second press
     * follows; a long press after 1.5 s. BOOT pulls the pin low when pressed. */
    const button_config_t config = {0};
    const button_gpio_config_t gpio = {.gpio_num = BOOT_BUTTON_GPIO,
                                       .active_level = 0};
    button_handle_t boot;
    if (iot_button_new_gpio_device(&config, &gpio, &boot) != ESP_OK) {
        ESP_LOGW("solis", "BOOT button unavailable");
        return;
    }
    iot_button_register_cb(boot, BUTTON_SINGLE_CLICK, NULL, on_click, NULL);
    iot_button_register_cb(boot, BUTTON_DOUBLE_CLICK, NULL, on_double_click,
                           NULL);
    iot_button_register_cb(boot, BUTTON_LONG_PRESS_START, NULL, on_long_press,
                           NULL);
}

/* bsp_display_start(), with more stack for LVGL's task, which runs all of ui/. Its
 * 8 KB left about 1 KB free after opening Settings' pages. Running out crashes
 * the board, and the simulator, with a computer's stack, can't show it. */
#define UI_STACK (12 * 1024)

static bool start_display(void)
{
    bsp_display_cfg_t config = {
        .lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG(),
        .rotation = ESP_LV_ADAPTER_ROTATE_0,
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE,
        .touch_flags = {.swap_xy = 0, .mirror_x = 1, .mirror_y = 1}};
    config.lv_adapter_cfg.task_stack_size = UI_STACK;
    return bsp_display_start_with_config(&config) != NULL;
}

void app_main(void)
{
    power_saving_init();
    store_init(); /* before the UI: apps load their saved state when they open */
    update_init();

    if (!start_display()) {
        ESP_LOGE("solis", "display failed to start");
        return;
    }

    sound_init();
    wifi_init(); /* off until the saved settings, applied by solis_ui_init, turn it on */
    power_init(); /* the I2C bus exists now (the BSP made it for touch); before the UI reads the battery */
    clock_chip_init(); /* before the UI shows the time */

    /* LVGL runs in its own task, so take its lock before touching the UI.
     * Despite the header comment, this returns ESP_OK rather than true. */
    ESP_ERROR_CHECK(bsp_display_lock(-1));
    solis_ui_init();
    bsp_display_unlock();

    buttons_init();
    power_watch_button(on_power_button);
    motion_init();
    solis_motion_t m;
    if (solis_platform_motion(&m)) {
        /* Lying face up, this should read about az = +1. */
        ESP_LOGI(
            "solis",
            "motion: a=(%.2f, %.2f, %.2f) g, rate=(%.1f, %.1f, %.1f) deg/s",
            m.ax, m.ay, m.az, m.gx, m.gy, m.gz);
    }
    ESP_LOGI("solis", "ready");
}
