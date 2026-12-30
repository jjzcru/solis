#include <time.h>

#include "bsp/esp-bsp.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "qmi8658.h"

#include "solis_platform.h"
#include "solis_ui.h"

const char *solis_platform_name(void)
{
    return "ESP32-S3";
}

void solis_platform_status(solis_status_t *out)
{
    time_t now = time(NULL);
    struct tm local;
    localtime_r(&now, &local);
    /* Nothing sets the clock yet (no RTC driver or SNTP), so it starts at 1970. */
    out->time_valid = local.tm_year + 1900 >= 2025;
    out->hour = local.tm_hour;
    out->minute = local.tm_min;
    out->battery_percent = -1; /* until there's an AXP2101 driver */
    out->charging = false;
    out->wifi_level = -1; /* until there's Wi-Fi */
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
static float gyro_bias[3]; /* sensor axes, deg/s: what it reads while perfectly still */

/* Gyroscopes read a small rate even when still (about 13 deg/s on one axis on
 * this board), which would slowly drag the eyes. Average a moment of readings at
 * startup and subtract them, unless the watch was moving at the time. */
static void measure_gyro_bias(void)
{
    float sum[3] = {0}, lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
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
            ESP_LOGW("solis", "watch moved while measuring the gyroscope offset; not correcting it");
            return;
        }
    }
    for (int k = 0; k < 3; k++) {
        gyro_bias[k] = sum[k] / n;
    }
    ESP_LOGI("solis", "gyroscope offset: (%.1f, %.1f, %.1f) deg/s", gyro_bias[0], gyro_bias[1], gyro_bias[2]);
}

static void motion_init(void)
{
    i2c_master_bus_handle_t bus = bsp_i2c_get_handle(); /* shared with touch; set up by the BSP */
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

void app_main(void)
{
    if (!bsp_display_start()) {
        ESP_LOGE("solis", "display failed to start");
        return;
    }

    /* LVGL runs in its own task, so take its lock before touching the UI.
     * Despite the header comment, this returns ESP_OK rather than true. */
    ESP_ERROR_CHECK(bsp_display_lock(-1));
    solis_ui_init();
    bsp_display_unlock();

    ESP_ERROR_CHECK(bsp_display_brightness_set(70));

    motion_init();
    solis_motion_t m;
    if (solis_platform_motion(&m)) {
        /* Lying face up, this should read about az = +1. */
        ESP_LOGI("solis", "motion: a=(%.2f, %.2f, %.2f) g, rate=(%.1f, %.1f, %.1f) deg/s",
                 m.ax, m.ay, m.az, m.gx, m.gy, m.gz);
    }
    ESP_LOGI("solis", "ready");
}
