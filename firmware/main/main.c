#include <time.h>

#include "bsp/esp-bsp.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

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
    ESP_LOGI("solis", "ready");
}
