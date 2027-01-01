/* Which time zone the watch is in, from its internet address: one HTTPS request
 * to ipinfo.io, which answers with just the zone's name ("America/Panama"). It
 * sends nothing but the request, though the service sees the address it comes
 * from, as any server would. Only when asked (Settings -> Date & Time). */
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "solis_platform.h"

#define URL "https://ipinfo.io/timezone"
#define TIMEOUT_MS 8000
#define STACK 8192 /* TLS needs most of it */

static const char *TAG = "zone";
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static solis_lookup_t state = SOLIS_LOOKUP_NONE;
static char found[SOLIS_CITY_MAX + 1];

static void finish(const char *name)
{
    portENTER_CRITICAL(&lock);
    if (name) {
        strncpy(found, name, SOLIS_CITY_MAX);
        found[SOLIS_CITY_MAX] = '\0';
    }
    state = name ? SOLIS_LOOKUP_FOUND : SOLIS_LOOKUP_FAILED;
    portEXIT_CRITICAL(&lock);
}

/* The reply's text, without the line end. False for anything but a short 200. */
static bool fetch(char *out, size_t size)
{
    const esp_http_client_config_t config = {
        .url = URL,
        .user_agent = "ESP32",
        .timeout_ms = TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        return false;
    }
    bool ok = false;
    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "can't reach the service: %s", esp_err_to_name(err));
    } else {
        esp_http_client_fetch_headers(client);
        int status = esp_http_client_get_status_code(client);
        int n = esp_http_client_read_response(client, out, (int)size - 1);
        ok = status == 200 && n > 0;
        out[n > 0 ? n : 0] = '\0';
        out[strcspn(out, "\r\n")] = '\0';
        if (!ok) {
            ESP_LOGW(TAG, "no answer (status %d)", status);
        }
    }
    esp_http_client_cleanup(client);
    return ok;
}

static void find_task(void *arg)
{
    (void)arg;
    char name[SOLIS_CITY_MAX + 1];
    bool ok = fetch(name, sizeof name);
    finish(ok ? name : NULL);
    vTaskDelete(NULL);
}

void solis_platform_time_zone_find(void)
{
    portENTER_CRITICAL(&lock);
    bool busy = state == SOLIS_LOOKUP_RUNNING;
    state = SOLIS_LOOKUP_RUNNING;
    portEXIT_CRITICAL(&lock);
    if (!busy &&
        xTaskCreate(find_task, "time zone", STACK, NULL, 2, NULL) != pdPASS) {
        ESP_LOGW(TAG, "no memory to look it up");
        finish(NULL);
    }
}

solis_lookup_t solis_platform_time_zone_found(char *city, size_t size)
{
    portENTER_CRITICAL(&lock);
    solis_lookup_t s = state;
    if (size) {
        strncpy(city, s == SOLIS_LOOKUP_FOUND ? found : "", size - 1);
        city[size - 1] = '\0';
    }
    portEXIT_CRITICAL(&lock);
    return s;
}
