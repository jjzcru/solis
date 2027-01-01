/* Wi-Fi as a station, behind solis_platform_wifi_*.
 *
 * ESP-IDF reports Wi-Fi through events on its own task. The handlers here only
 * update a little state under a lock; the UI reads it by polling, so nothing
 * from the event task ever touches LVGL. Credentials aren't kept by ESP-IDF
 * (storage is RAM); the UI saves the network (solis_settings.c).
 *
 * Once connected, SNTP sets the clock from pool.ntp.org, unless it's set by hand
 * (wifi_set_time_auto). */
#include "wifi.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "clock_chip.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "portal.h"
#include "solis_platform.h"

#define MAX_RETRIES 3
#define MAX_RECORDS 20
/* Router beacons (about 102 ms each) between listens, for wifi_listen_less. */
#define LISTEN_INTERVAL 10

static const char *TAG = "wifi";
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

static esp_netif_t *netif;
static bool ready;   /* initialised */
static bool started; /* esp_wifi_start finished (STA_START) */
/* Asked for before the radio started, or during a join (a scan can't run then):
 * started once the radio is up and any join is over. */
static bool scan_wanted;
static bool connect_wanted;
static solis_wifi_state_t state = SOLIS_WIFI_OFF;
static char ssid_now[SOLIS_WIFI_SSID_MAX + 1];
static int retries;
static bool scanning;
static solis_wifi_network_t found[MAX_RECORDS];
static int found_count;
/* SNTP, started and stopped from the event task and the UI's: under its lock. */
static SemaphoreHandle_t sntp_lock;
static bool sntp_started;
static bool sntp_online; /* there has been a connection, so it can start */
static bool sntp_wanted = true;

static wifi_ap_record_t
    records[MAX_RECORDS]; /* static: the event task's stack is small */

static void set_state(solis_wifi_state_t s)
{
    portENTER_CRITICAL(&lock);
    state = s;
    portEXIT_CRITICAL(&lock);
}

static void on_time_set(struct timeval *now)
{
    (void)now;
    clock_chip_save(); /* for when the watch is off */
}

static void update_sntp(void)
{
    if (sntp_wanted && sntp_online && !sntp_started) {
        /* The clock, from the internet; time_valid turns true once it's set. */
        esp_sntp_config_t config =
            ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        config.sync_cb = on_time_set;
        sntp_started = esp_netif_sntp_init(&config) == ESP_OK;
    } else if (!sntp_wanted && sntp_started) {
        esp_netif_sntp_deinit();
        sntp_started = false;
    }
}

void wifi_set_time_auto(bool on)
{
    if (!ready) {
        return;
    }
    xSemaphoreTake(sntp_lock, portMAX_DELAY);
    sntp_wanted = on;
    update_sntp();
    xSemaphoreGive(sntp_lock);
}

static void start_scan(void)
{
    if (esp_wifi_scan_start(NULL, false) == ESP_OK) {
        scanning = true;
    } else {
        scanning = false; /* busy (connecting); the UI can ask again */
    }
}

/* Starts one attempt at the network. Its outcome arrives as an event, unless it
 * can't even start (a scan was running, for one): then no event comes, so it
 * counts as failed here, and the UI tries again later. */
static void try_join(void)
{
    esp_err_t err = esp_wifi_connect();
    if (err == ESP_OK || err == ESP_ERR_WIFI_CONN) { /* CONN: already trying */
        return;
    }
    ESP_LOGW(TAG, "can't start joining %s: %s", ssid_now, esp_err_to_name(err));
    set_state(SOLIS_WIFI_FAILED);
    if (scan_wanted) {
        scan_wanted = false;
        start_scan();
    }
}

/* Strongest first, each name once, hidden networks left out. */
static void collect_scan(void)
{
    uint16_t n = MAX_RECORDS;
    if (esp_wifi_scan_get_ap_records(&n, records) != ESP_OK) {
        n = 0;
    }
    for (int i = 1; i < n; i++) { /* insertion sort by signal */
        wifi_ap_record_t r = records[i];
        int j = i - 1;
        while (j >= 0 && records[j].rssi < r.rssi) {
            records[j + 1] = records[j];
            j--;
        }
        records[j + 1] = r;
    }
    portENTER_CRITICAL(&lock);
    found_count = 0;
    for (int i = 0; i < n; i++) {
        const char *name = (const char *)records[i].ssid;
        bool seen = !name[0];
        for (int k = 0; k < found_count && !seen; k++) {
            seen = strcmp(found[k].ssid, name) == 0;
        }
        if (seen) {
            continue;
        }
        solis_wifi_network_t *f = &found[found_count++];
        strncpy(f->ssid, name, SOLIS_WIFI_SSID_MAX);
        f->ssid[SOLIS_WIFI_SSID_MAX] = '\0';
        f->rssi = records[i].rssi;
        f->secure = records[i].authmode != WIFI_AUTH_OPEN;
    }
    scanning = false;
    portEXIT_CRITICAL(&lock);
}

/* The network isn't there: no use insisting, as another may be. */
static bool absent(uint8_t reason)
{
    return reason == WIFI_REASON_NO_AP_FOUND;
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        started = true;
        if (connect_wanted) {
            try_join(); /* a wanted scan waits for the join */
        } else if (scan_wanted) {
            scan_wanted = false;
            start_scan();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        /* Turns IPv6 on. A global address follows by itself if the router
         * announces one (CONFIG_LWIP_IPV6_AUTOCONFIG). */
        esp_netif_create_ip6_linklocal(netif);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_STOP) {
        started = false;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        const wifi_event_sta_scan_done_t *d = data;
        if (d->status == 0) {
            collect_scan();
        } else { /* dropped for a join: keep the last results */
            esp_wifi_clear_ap_list();
            scanning = scan_wanted;
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *d = data;
        if (!connect_wanted) {
            if (state != SOLIS_WIFI_OFF && state != SOLIS_WIFI_FAILED) {
                set_state(SOLIS_WIFI_IDLE);
            }
            return;
        }
        if (state == SOLIS_WIFI_CONNECTED) {
            ESP_LOGW(TAG, "lost %s (reason %d), rejoining", ssid_now,
                     d->reason);
            retries = 0;
            set_state(SOLIS_WIFI_CONNECTING);
            try_join();
        } else if (retries < (absent(d->reason) ? 1 : MAX_RETRIES)) {
            retries++;
            try_join();
        } else {
            ESP_LOGW(TAG, "couldn't join %s (reason %d)", ssid_now, d->reason);
            connect_wanted = false;
            set_state(SOLIS_WIFI_FAILED);
            if (scan_wanted) {
                scan_wanted = false;
                start_scan();
            }
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ip = data;
        ESP_LOGI(TAG, "joined %s, address " IPSTR, ssid_now,
                 IP2STR(&ip->ip_info.ip));
        retries = 0;
        set_state(SOLIS_WIFI_CONNECTED);
        if (scan_wanted) {
            scan_wanted = false;
            start_scan();
        }
        xSemaphoreTake(sntp_lock, portMAX_DELAY);
        sntp_online = true;
        update_sntp();
        xSemaphoreGive(sntp_lock);
    }
}

bool wifi_init(void)
{
    sntp_lock = xSemaphoreCreateMutex();
    if (!sntp_lock) {
        return false;
    }
    esp_err_t err = esp_netif_init();
    if (err == ESP_OK) {
        err = esp_event_loop_create_default();
        if (err == ESP_ERR_INVALID_STATE) {
            err = ESP_OK; /* someone made it already */
        }
    }
    if (err == ESP_OK) {
        netif = esp_netif_create_default_wifi_sta();
        wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&config);
    }
    if (err == ESP_OK) {
        esp_wifi_set_storage(WIFI_STORAGE_RAM);
        esp_wifi_set_mode(WIFI_MODE_STA);
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event,
                                   NULL);
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event,
                                   NULL);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi unavailable: %s", esp_err_to_name(err));
        return false;
    }
    ready = true;
    return true;
}

void wifi_listen_less(bool less)
{
    if (ready) {
        esp_err_t err =
            esp_wifi_set_ps(less ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "can't change power saving: %s",
                     esp_err_to_name(err));
        }
    }
}

/* ---- solis_platform_wifi_* ---- */

bool solis_platform_wifi_available(void)
{
    return ready;
}

void solis_platform_wifi_enable(bool on)
{
    if (!ready || on == (state != SOLIS_WIFI_OFF)) {
        return;
    }
    if (on) {
        set_state(SOLIS_WIFI_IDLE);
        esp_wifi_start();
    } else {
        solis_platform_portal_stop(); /* the hotspot goes with it */
        connect_wanted = scan_wanted = false;
        set_state(SOLIS_WIFI_OFF);
        esp_wifi_stop();
        portENTER_CRITICAL(&lock);
        found_count = 0;
        scanning = false;
        ssid_now[0] = '\0';
        portEXIT_CRITICAL(&lock);
    }
}

void solis_platform_wifi_scan(void)
{
    if (!ready || state == SOLIS_WIFI_OFF || scanning) {
        return;
    }
    if (!started || state == SOLIS_WIFI_CONNECTING) {
        scan_wanted = true;
        scanning = true; /* as far as the UI is concerned */
        return;
    }
    start_scan();
}

bool solis_platform_wifi_scanning(void)
{
    return scanning;
}

int solis_platform_wifi_networks(solis_wifi_network_t *out, int max)
{
    portENTER_CRITICAL(&lock);
    int n = found_count < max ? found_count : max;
    memcpy(out, found, (size_t)n * sizeof *out);
    portEXIT_CRITICAL(&lock);
    return n;
}

void solis_platform_wifi_connect(const char *ssid, const char *password)
{
    if (!ready || state == SOLIS_WIFI_OFF) {
        return;
    }
    /* Leave the current network first: esp_wifi_set_config refuses while connecting. */
    connect_wanted = false;
    if (scanning && !scan_wanted) {
        esp_wifi_scan_stop(); /* joining can't start during one */
    }
    esp_wifi_disconnect();

    wifi_config_t config = {0};
    /* A 32-byte name fills the field, with no terminator: ESP-IDF allows it. */
    memcpy(config.sta.ssid, ssid, strnlen(ssid, sizeof config.sta.ssid));
    strncpy((char *)config.sta.password, password ? password : "",
            sizeof config.sta.password);
    config.sta.pmf_cfg.capable = true;
    config.sta.listen_interval = LISTEN_INTERVAL;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &config);

    portENTER_CRITICAL(&lock);
    strncpy(ssid_now, ssid, SOLIS_WIFI_SSID_MAX);
    ssid_now[SOLIS_WIFI_SSID_MAX] = '\0';
    state = err == ESP_OK ? SOLIS_WIFI_CONNECTING : SOLIS_WIFI_FAILED;
    portEXIT_CRITICAL(&lock);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "can't set up %s: %s", ssid, esp_err_to_name(err));
        return;
    }
    retries = 0;
    connect_wanted = true;
    if (started) {
        try_join(); /* otherwise STA_START does it */
    }
}

void solis_platform_wifi_disconnect(void)
{
    if (!ready || state == SOLIS_WIFI_OFF) {
        return;
    }
    connect_wanted = false;
    esp_wifi_disconnect();
    portENTER_CRITICAL(&lock);
    state = SOLIS_WIFI_IDLE;
    ssid_now[0] = '\0';
    portEXIT_CRITICAL(&lock);
}

solis_wifi_state_t solis_platform_wifi_state(char *ssid, size_t size)
{
    portENTER_CRITICAL(&lock);
    solis_wifi_state_t s = state;
    if (ssid && size) {
        strncpy(ssid, s == SOLIS_WIFI_OFF ? "" : ssid_now, size - 1);
        ssid[size - 1] = '\0';
    }
    portEXIT_CRITICAL(&lock);
    return s;
}

void solis_platform_network(solis_network_info_t *out)
{
    *out = (solis_network_info_t){0};
    uint8_t mac[6];
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        snprintf(out->mac, sizeof out->mac, "%02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
    if (solis_platform_wifi_state(NULL, 0) != SOLIS_WIFI_CONNECTED) {
        return;
    }
    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        out->rssi = ap.rssi;
    }
    esp_netif_ip_info_t ip;
    if (esp_netif_get_ip_info(netif, &ip) == ESP_OK && ip.ip.addr) {
        esp_ip4addr_ntoa(&ip.ip, out->ipv4, sizeof out->ipv4);
    }
    esp_ip6_addr_t ip6;
    if (esp_netif_get_ip6_global(netif, &ip6) == ESP_OK ||
        esp_netif_get_ip6_linklocal(netif, &ip6) == ESP_OK) {
        inet_ntop(AF_INET6, ip6.addr, out->ipv6, sizeof out->ipv6);
    }
}

int wifi_signal_bars(void)
{
    if (state == SOLIS_WIFI_OFF) {
        return -1;
    }
    wifi_ap_record_t ap;
    if (state != SOLIS_WIFI_CONNECTED ||
        esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
        return 0;
    }
    return ap.rssi > -60 ? 3 : ap.rssi > -70 ? 2 : 1;
}
