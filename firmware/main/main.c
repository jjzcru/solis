#include "bsp/esp-bsp.h"
#include "esp_err.h"
#include "esp_log.h"

#include "solis_platform.h"
#include "solis_ui.h"

const char *solis_platform_name(void)
{
    return "ESP32-S3";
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
