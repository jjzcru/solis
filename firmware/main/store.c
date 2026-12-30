/* solis_store.h on the board: NVS, ESP-IDF's key-value store in the "nvs" flash
 * partition (see partitions.csv). NVS spreads writes across the partition to
 * even out flash wear, and a write either completes or doesn't happen, so a
 * power cut never leaves half a value. */
#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "solis_store.h"
#include "store.h"

static const char *TAG = "store";
static bool ready;

void store_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        /* Full, or written by a newer NVS format: start again rather than fail. */
        ESP_LOGW(TAG, "NVS partition unusable (%s); erasing it",
                 esp_err_to_name(err));
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS unavailable: %s", esp_err_to_name(err));
        return;
    }
    ready = true;
}

static bool valid(const char *ns, const char *key)
{
    return ready && ns && key && ns[0] && key[0] &&
           strlen(ns) <= SOLIS_STORE_NAME_MAX &&
           strlen(key) <= SOLIS_STORE_NAME_MAX;
}

/* Opens `ns`; reading a namespace that was never written isn't an error, just empty. */
static bool open_ns(const char *ns, nvs_open_mode_t mode, nvs_handle_t *handle)
{
    esp_err_t err = nvs_open(ns, mode, handle);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW(TAG, "open %s: %s", ns, esp_err_to_name(err));
    }
    return err == ESP_OK;
}

static bool finish_write(nvs_handle_t handle, esp_err_t err, const char *ns,
                         const char *key)
{
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "write %s/%s: %s", ns, key, esp_err_to_name(err));
    }
    return err == ESP_OK;
}

bool solis_store_get_i32(const char *ns, const char *key, int32_t *out)
{
    nvs_handle_t h;
    if (!valid(ns, key) || !open_ns(ns, NVS_READONLY, &h)) {
        return false;
    }
    bool ok = nvs_get_i32(h, key, out) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool solis_store_set_i32(const char *ns, const char *key, int32_t value)
{
    nvs_handle_t h;
    if (!valid(ns, key) || !open_ns(ns, NVS_READWRITE, &h)) {
        return false;
    }
    return finish_write(h, nvs_set_i32(h, key, value), ns, key);
}

bool solis_store_get_str(const char *ns, const char *key, char *out,
                         size_t size)
{
    nvs_handle_t h;
    if (!valid(ns, key) || !open_ns(ns, NVS_READONLY, &h)) {
        return false;
    }
    bool ok = nvs_get_str(h, key, out, &size) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool solis_store_set_str(const char *ns, const char *key, const char *value)
{
    nvs_handle_t h;
    if (!valid(ns, key) || !value || !open_ns(ns, NVS_READWRITE, &h)) {
        return false;
    }
    return finish_write(h, nvs_set_str(h, key, value), ns, key);
}

bool solis_store_get_blob(const char *ns, const char *key, void *out,
                          size_t *size)
{
    nvs_handle_t h;
    if (!valid(ns, key) || !size || !open_ns(ns, NVS_READONLY, &h)) {
        return false;
    }
    bool ok = nvs_get_blob(h, key, out, size) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool solis_store_set_blob(const char *ns, const char *key, const void *value,
                          size_t size)
{
    nvs_handle_t h;
    if (!valid(ns, key) || !value || !open_ns(ns, NVS_READWRITE, &h)) {
        return false;
    }
    return finish_write(h, nvs_set_blob(h, key, value, size), ns, key);
}

bool solis_store_erase(const char *ns, const char *key)
{
    nvs_handle_t h;
    if (!valid(ns, key)) {
        return false;
    }
    if (!open_ns(ns, NVS_READWRITE, &h)) {
        return true; /* no namespace, so no key */
    }
    esp_err_t err = nvs_erase_key(h, key);
    return finish_write(h, err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err, ns,
                        key);
}
