/* New versions of Solis, over Wi-Fi, from either of two places:
 *
 *   GitHub   the latest release of the repository: solis-update.txt says what it
 *            is (solis_update_info.h), solis.bin is the firmware. Over HTTPS.
 *   the Mac  while `tools/dev/fw.sh serve` runs there. The watch asks its network
 *            (UDP broadcast) with a number made up for the occasion, and the Mac
 *            answers with the same text, signed along with that number. Only a
 *            Mac holding the private half of the key this firmware was built
 *            with can do that; nobody else on the network can offer an update.
 *
 * The firmware is written to the place not running (partitions.csv) and checked
 * against the SHA-256 in the text before the watch is told to start from it. The
 * bootloader goes back to the version before if the new one doesn't get as far
 * as solis_platform_update_keep. */
#include "update.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "mbedtls/base64.h"
#include "mbedtls/md.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "solis_platform.h"
#include "solis_store.h"
#include "solis_updates.h"

#define GITHUB "https://github.com/jjzcru/solis/releases/latest/download/"
#define MAC_PORT 18230 /* tools/update/serve.py */
#define MAC_TRIES 3
#define MAC_WAIT_MS 700
#define TIMEOUT_MS 15000
#define STACK 10240 /* TLS needs most of it */
#define CHUNK 4096
#define MAX_TEXT 1400 /* one packet */
#define MAX_REDIRECTS 5

static const char *TAG = "update";
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static solis_update_t now;
static char url[96];        /* where the firmware of `now` is */
static char running[32];    /* the version asking */

static void set_state(solis_update_state_t state)
{
    portENTER_CRITICAL(&lock);
    now.state = state;
    portEXIT_CRITICAL(&lock);
}

static void set_available(const solis_update_info_t *info, bool from_mac)
{
    portENTER_CRITICAL(&lock);
    now = (solis_update_t){.state = SOLIS_UPDATE_AVAILABLE,
                           .from_mac = from_mac,
                           .info = *info};
    portEXIT_CRITICAL(&lock);
    ESP_LOGI(TAG, "%s is available from %s", info->version,
             from_mac ? "the Mac" : "GitHub");
}

static void to_hex(const uint8_t *in, size_t n, char *out)
{
    for (size_t i = 0; i < n; i++) {
        sprintf(out + i * 2, "%02x", in[i]);
    }
}

/* ---- over HTTP ---- */

/* Connects and follows redirects, as GitHub's downloads need. The status, or -1. */
static int open_url(esp_http_client_handle_t client)
{
    for (int i = 0; i <= MAX_REDIRECTS; i++) {
        esp_err_t err = esp_http_client_open(client, 0);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "can't connect: %s", esp_err_to_name(err));
            return -1;
        }
        if (esp_http_client_fetch_headers(client) < 0) {
            return -1;
        }
        int status = esp_http_client_get_status_code(client);
        if (status < 301 || status > 308 || status == 304) {
            return status;
        }
        if (esp_http_client_set_redirection(client) != ESP_OK) {
            return -1;
        }
        esp_http_client_close(client);
    }
    return -1;
}

static esp_http_client_handle_t client_for(const char *address)
{
    const esp_http_client_config_t config = {
        .url = address,
        .user_agent = "ESP32",
        .timeout_ms = TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = CHUNK,    /* GitHub's redirects are long */
        .buffer_size_tx = CHUNK, /* and have to be sent back */
    };
    return esp_http_client_init(&config);
}

/* ---- the Mac ---- */

static bool verify(const char *nonce, const char *text, size_t length,
                   const char *signature_hex)
{
    char key64[200];
    uint8_t key[150], signature[80], hash[32];
    size_t key_length, n = strspn(signature_hex, "0123456789abcdef");
    if (n % 2 || n / 2 > sizeof signature ||
        !solis_store_get_str(SOLIS_UPDATES_NS, "mac_key", key64,
                             sizeof key64) ||
        mbedtls_base64_decode(key, sizeof key, &key_length,
                              (const uint8_t *)key64, strlen(key64)) != 0) {
        return false;
    }
    for (size_t i = 0; i < n / 2; i++) {
        unsigned byte;
        sscanf(signature_hex + i * 2, "%2x", &byte);
        signature[i] = (uint8_t)byte;
    }
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    mbedtls_sha256_update(&sha, (const uint8_t *)nonce, strlen(nonce));
    mbedtls_sha256_update(&sha, (const uint8_t *)"\n", 1);
    mbedtls_sha256_update(&sha, (const uint8_t *)text, length);
    mbedtls_sha256_finish(&sha, hash);
    mbedtls_sha256_free(&sha);

    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    bool ok = mbedtls_pk_parse_public_key(&pk, key, key_length) == 0 &&
              mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof hash,
                                signature, n / 2) == 0;
    mbedtls_pk_free(&pk);
    return ok;
}

/* A reply: the text, then "port <n>", then "signature <hex>" of all before it. */
static bool read_reply(const char *nonce, char *reply, const char *from,
                       solis_update_info_t *info)
{
    char *signature = strstr(reply, "\nsignature ");
    if (!signature) {
        return false;
    }
    signature++; /* the line end before it is signed too */
    if (!verify(nonce, reply, (size_t)(signature - reply),
                signature + strlen("signature "))) {
        ESP_LOGW(TAG, "ignored an offer from %s: not signed by the Mac this "
                      "was built on", from);
        return false;
    }
    *signature = '\0';
    const char *port = strstr(reply, "\nport ");
    int number = port ? atoi(port + strlen("\nport ")) : 0;
    if (number <= 0 || number > 65535 || !solis_update_parse(reply, info)) {
        return false;
    }
    snprintf(url, sizeof url, "http://%s:%d/solis.bin", from, number);
    return true;
}

static bool ask_mac(solis_update_info_t *info)
{
    char key[200];
    esp_netif_ip_info_t ip;
    esp_netif_t *wifi = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!solis_store_get_str(SOLIS_UPDATES_NS, "mac_key", key, sizeof key) ||
        !wifi || esp_netif_get_ip_info(wifi, &ip) != ESP_OK) {
        return false;
    }
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    char *reply = malloc(MAX_TEXT + 1);
    if (s < 0 || !reply) {
        free(reply);
        if (s >= 0) {
            close(s);
        }
        return false;
    }
    int on = 1;
    const struct timeval wait = {.tv_usec = MAC_WAIT_MS * 1000};
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    const struct sockaddr_in everyone = {
        .sin_family = AF_INET,
        .sin_port = htons(MAC_PORT),
        .sin_addr.s_addr = ip.ip.addr | ~ip.netmask.addr,
    };
    uint8_t random[16];
    char nonce[33], question[64];
    esp_fill_random(random, sizeof random);
    to_hex(random, sizeof random, nonce);
    snprintf(question, sizeof question, "solis-update? %s", nonce);

    bool found = false;
    for (int i = 0; i < MAC_TRIES && !found; i++) {
        sendto(s, question, strlen(question), 0,
               (const struct sockaddr *)&everyone, sizeof everyone);
        /* Others may answer too: a few, so none can keep the real one out. */
        for (int k = 0; k < 8 && !found; k++) {
            struct sockaddr_in sender;
            socklen_t length = sizeof sender;
            int n = recvfrom(s, reply, MAX_TEXT, 0, (struct sockaddr *)&sender,
                             &length);
            if (n <= 0) {
                break;
            }
            reply[n] = '\0';
            char from[16];
            inet_ntoa_r(sender.sin_addr, from, sizeof from);
            found = read_reply(nonce, reply, from, info);
        }
    }
    close(s);
    free(reply);
    return found;
}

/* ---- checking ---- */

static void check_task(void *arg)
{
    (void)arg;
    solis_update_info_t info;
    char build[17];
    to_hex(esp_app_get_description()->app_elf_sha256, 8, build);

    /* Any other build than this one: that's what it's for. */
    if (ask_mac(&info) && strcmp(info.build, build) != 0) {
        set_available(&info, true);
        vTaskDelete(NULL);
    }

    solis_update_state_t outcome = SOLIS_UPDATE_CHECK_FAILED;
    esp_http_client_handle_t client = client_for(GITHUB "solis-update.txt");
    char *text = malloc(MAX_TEXT + 1);
    if (client && text) {
        int status = open_url(client);
        if (status == 404) {
            outcome = SOLIS_UPDATE_CURRENT; /* a release with no firmware */
        } else if (status == 200) {
            int n = esp_http_client_read_response(client, text, MAX_TEXT);
            text[n > 0 ? n : 0] = '\0';
            if (solis_update_parse(text, &info)) {
                outcome = solis_update_is_newer(info.version, running)
                              ? SOLIS_UPDATE_AVAILABLE
                              : SOLIS_UPDATE_CURRENT;
            }
        }
        ESP_LOGI(TAG, "GitHub: status %d, %s", status,
                 outcome == SOLIS_UPDATE_AVAILABLE ? "a new version"
                 : outcome == SOLIS_UPDATE_CURRENT ? "up to date"
                                                   : "couldn't check");
    }
    if (client) {
        esp_http_client_cleanup(client);
    }
    free(text);
    if (outcome == SOLIS_UPDATE_AVAILABLE) {
        snprintf(url, sizeof url, GITHUB "solis.bin");
        set_available(&info, false);
    } else {
        set_state(outcome);
    }
    vTaskDelete(NULL);
}

void solis_platform_update_check(const char *version)
{
    portENTER_CRITICAL(&lock);
    bool busy = now.state == SOLIS_UPDATE_CHECKING ||
                now.state == SOLIS_UPDATE_INSTALLING ||
                now.state == SOLIS_UPDATE_INSTALLED;
    if (!busy) {
        now = (solis_update_t){.state = SOLIS_UPDATE_CHECKING};
    }
    portEXIT_CRITICAL(&lock);
    if (busy) {
        return;
    }
    snprintf(running, sizeof running, "%s", version);
    if (xTaskCreate(check_task, "update", STACK, NULL, 2, NULL) != pdPASS) {
        ESP_LOGW(TAG, "no memory to check");
        set_state(SOLIS_UPDATE_CHECK_FAILED);
    }
}

/* ---- installing ---- */

/* Downloads it into `ota`. True if what came is exactly what was announced. */
static bool download(esp_http_client_handle_t client, esp_ota_handle_t ota,
                     const solis_update_info_t *info)
{
    int status = open_url(client);
    uint8_t *data = malloc(CHUNK);
    if (status != 200 || !data) {
        ESP_LOGW(TAG, "can't download it (status %d)", status);
        free(data);
        return false;
    }
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    uint32_t done = 0;
    bool ok = true;
    while (ok && done < info->size) {
        int n = esp_http_client_read(client, (char *)data, CHUNK);
        if (n <= 0 || (uint32_t)n > info->size - done ||
            esp_ota_write(ota, data, (size_t)n) != ESP_OK) {
            ESP_LOGW(TAG, "stopped after %" PRIu32 " bytes", done);
            ok = false;
            break;
        }
        mbedtls_sha256_update(&sha, data, (size_t)n);
        done += (uint32_t)n;
        int percent = (int)((uint64_t)done * 100 / info->size);
        portENTER_CRITICAL(&lock);
        now.percent = percent;
        portEXIT_CRITICAL(&lock);
    }
    uint8_t hash[32];
    char hex[65];
    mbedtls_sha256_finish(&sha, hash);
    mbedtls_sha256_free(&sha);
    free(data);
    to_hex(hash, sizeof hash, hex);
    if (ok && strcmp(hex, info->sha256) != 0) {
        ESP_LOGW(TAG, "what came isn't what was announced");
        ok = false;
    }
    return ok;
}

static void install_task(void *arg)
{
    (void)arg;
    solis_update_info_t info = now.info; /* nothing changes it meanwhile */
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    esp_http_client_handle_t client = client_for(url);
    esp_ota_handle_t ota;
    bool ok = false;
    if (client && target && info.size <= target->size &&
        esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &ota) == ESP_OK) {
        ESP_LOGI(TAG, "installing %s in %s", info.version, target->label);
        if (download(client, ota, &info)) {
            /* Checks the image itself too. */
            ok = esp_ota_end(ota) == ESP_OK &&
                 esp_ota_set_boot_partition(target) == ESP_OK;
        } else {
            esp_ota_abort(ota);
        }
    }
    if (client) {
        esp_http_client_cleanup(client);
    }
    ESP_LOGI(TAG, "%s", ok ? "installed" : "not installed");
    set_state(ok ? SOLIS_UPDATE_INSTALLED : SOLIS_UPDATE_INSTALL_FAILED);
    vTaskDelete(NULL);
}

void solis_platform_update_install(void)
{
    portENTER_CRITICAL(&lock);
    bool can = now.state == SOLIS_UPDATE_AVAILABLE ||
               now.state == SOLIS_UPDATE_INSTALL_FAILED;
    if (can) {
        now.state = SOLIS_UPDATE_INSTALLING;
        now.percent = 0;
    }
    portEXIT_CRITICAL(&lock);
    if (can &&
        xTaskCreate(install_task, "update", STACK, NULL, 2, NULL) != pdPASS) {
        ESP_LOGW(TAG, "no memory to install it");
        set_state(SOLIS_UPDATE_INSTALL_FAILED);
    }
}

void solis_platform_update(solis_update_t *out)
{
    portENTER_CRITICAL(&lock);
    *out = now;
    portEXIT_CRITICAL(&lock);
}

void solis_platform_restart(void)
{
    esp_restart();
}

void solis_platform_update_keep(void)
{
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) ==
            ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "the new version works: keeping it");
        esp_ota_mark_app_valid_cancel_rollback();
    }
}

void update_init(void)
{
    const esp_partition_t *failed = esp_ota_get_last_invalid_partition();
    ESP_LOGI(TAG, "running from %s%s", esp_ota_get_running_partition()->label,
             failed ? "; the other place has a version that didn't work" : "");
#ifdef SOLIS_UPDATE_KEY
    /* Kept in the store: a release from GitHub doesn't know this Mac. */
    char saved[200];
    if (!solis_store_get_str(SOLIS_UPDATES_NS, "mac_key", saved,
                             sizeof saved) ||
        strcmp(saved, SOLIS_UPDATE_KEY) != 0) {
        solis_store_set_str(SOLIS_UPDATES_NS, "mac_key", SOLIS_UPDATE_KEY);
        ESP_LOGI(TAG, "trusting the Mac this was built on");
    }
#endif
}
