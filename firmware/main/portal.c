/* The setup hotspot, behind solis_platform_portal_*: a Wi-Fi network of the
 * watch's own, alongside its normal connection (AP+STA), where a phone opens
 * the setup page (ui/portal) to choose the watch's network.
 *
 * Three pieces make phones open the page by themselves (a captive portal):
 *   - DHCP option 114 hands joining phones the page's address,
 *   - a DNS server answers every name with the watch's address, and
 *   - the web server sends any unknown path (a phone's connectivity check) to
 *     the page.
 *
 * The hotspot has a fresh random WPA2 password each time, shown on the watch,
 * so only someone looking at it can join. The web server runs on its own task;
 * it hands a submitted network over under a lock, and the UI takes it from
 * there (solis_platform_portal_take), so nothing here touches LVGL. */
#include "portal.h"

#include <stdlib.h>
#include <string.h>

#include "esp_netif.h" /* before dns_server.h, which uses its types */
#include "dns_server.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "lwip/inet.h"
#include "solis_name.h"
#include "solis_platform.h"
#include "solis_portal.h"

#define MAX_BODY 512
#define REPLY_SIZE 4096

static const char *TAG = "portal";
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

static esp_netif_t *ap_netif;
static httpd_handle_t server;
static dns_server_handle_t dns;
static bool running;
static bool ap_on; /* the radio is in AP+STA mode */
static volatile int clients;
static bool events_registered;

static struct {
    bool submitted;
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    char password[SOLIS_WIFI_PASSWORD_MAX + 1];
} submission;

static void on_ap_event(void *arg, esp_event_base_t base, int32_t id,
                        void *data)
{
    (void)arg;
    (void)base;
    (void)data;
    if (id == WIFI_EVENT_AP_STACONNECTED) {
        clients++;
        ESP_LOGI(TAG, "a device joined the hotspot");
    } else if (id == WIFI_EVENT_AP_STADISCONNECTED && clients > 0) {
        clients--;
    }
}

/* Every request: read it, let ui/portal decide the reply, send it. */
static esp_err_t handle(httpd_req_t *req)
{
    char body[MAX_BODY + 1] = "";
    if (req->method == HTTP_POST) {
        if (req->content_len > MAX_BODY) {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Too long");
            return ESP_OK;
        }
        size_t got = 0;
        while (got < req->content_len) {
            int n = httpd_req_recv(req, body + got, req->content_len - got);
            if (n == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            if (n <= 0) {
                return ESP_FAIL;
            }
            got += (size_t)n;
        }
        body[got] = '\0';
    }

    char *buf = malloc(REPLY_SIZE);
    if (!buf) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,
                            "Out of memory");
        return ESP_OK;
    }
    solis_portal_reply_t reply;
    solis_portal_handle(req->method == HTTP_POST ? "POST" : "GET", req->uri,
                        body, buf, REPLY_SIZE, &reply);
    memset(body, 0, sizeof body); /* it may hold a password */

    if (reply.submitted) {
        portENTER_CRITICAL(&lock);
        submission.submitted = true;
        memcpy(submission.ssid, reply.ssid, sizeof submission.ssid);
        memcpy(submission.password, reply.password, sizeof submission.password);
        portEXIT_CRITICAL(&lock);
        memset(reply.password, 0, sizeof reply.password);
    }

    char status[32];
    snprintf(status, sizeof status, "%d %s", reply.status, reply.reason);
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, reply.type);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (reply.location) {
        httpd_resp_set_hdr(req, "Location", reply.location);
    }
    esp_err_t err = httpd_resp_send(req, reply.body, (ssize_t)reply.length);
    free(buf);
    return err;
}

static unsigned random_number(void)
{
    return esp_random();
}

/* DHCP option 114: tells joining phones where the page is. ESP-IDF keeps the
 * pointer, not a copy, so the address lives here. */
static char page_url[32];

static void announce_page(const char *url)
{
    snprintf(page_url, sizeof page_url, "%s", url);
    esp_netif_dhcps_stop(ap_netif);
    esp_netif_dhcps_option(ap_netif, ESP_NETIF_OP_SET,
                           ESP_NETIF_CAPTIVEPORTAL_URI, page_url,
                           strlen(page_url));
    esp_netif_dhcps_start(ap_netif);
}

bool solis_platform_portal_start(const char *name, solis_portal_t *out)
{
    if (running) {
        return true;
    }
    if (solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_OFF) {
        return false;
    }
    if (!ap_netif) {
        ap_netif = esp_netif_create_default_wifi_ap();
    }
    if (!events_registered) {
        esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_AP_STACONNECTED,
                                   on_ap_event, NULL);
        esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_AP_STADISCONNECTED,
                                   on_ap_event, NULL);
        events_registered = true;
    }
    if (esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK) {
        ESP_LOGE(TAG, "can't turn the hotspot on");
        return false;
    }
    ap_on = true;

    /* The watch's name and the end of the hotspot's address: the same each time
     * for this watch, different from the next one. */
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_AP, mac);
    char tail[SOLIS_NAME_TAIL_MAX + 1];
    snprintf(tail, sizeof tail, "%02X%02X", mac[4], mac[5]);
    solis_name_ssid(name, tail, out->ssid);
    solis_portal_make_password(out->password, 10, random_number);

    wifi_config_t config = {0};
    memcpy(config.ap.ssid, out->ssid, strlen(out->ssid));
    config.ap.ssid_len = (uint8_t)strlen(out->ssid);
    memcpy(config.ap.password, out->password, strlen(out->password));
    config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    config.ap.max_connection = 2;
    config.ap.channel =
        1; /* moves to the station's channel when it joins a network */
    if (esp_wifi_set_config(WIFI_IF_AP, &config) != ESP_OK) {
        ESP_LOGE(TAG, "can't set up the hotspot");
        solis_platform_portal_stop();
        return false;
    }

    esp_netif_ip_info_t ip;
    esp_netif_get_ip_info(ap_netif, &ip);
    char address[16];
    inet_ntoa_r(ip.ip.addr, address, sizeof address);
    snprintf(out->url, sizeof out->url, "http://%s", address);
    announce_page(out->url);

    dns_server_config_t dns_config =
        DNS_SERVER_CONFIG_SINGLE("*", "WIFI_AP_DEF");
    dns = start_dns_server(&dns_config);

    httpd_config_t http = HTTPD_DEFAULT_CONFIG();
    http.uri_match_fn = httpd_uri_match_wildcard;
    http.max_open_sockets =
        10; /* phones open several at once; within LWIP_MAX_SOCKETS 16 */
    http.lru_purge_enable = true;
    http.stack_size = 6144;
    if (httpd_start(&server, &http) != ESP_OK) {
        ESP_LOGE(TAG, "can't start the web server");
        solis_platform_portal_stop();
        return false;
    }
    const httpd_uri_t get = {
        .uri = "/*", .method = HTTP_GET, .handler = handle};
    const httpd_uri_t post = {
        .uri = "/*", .method = HTTP_POST, .handler = handle};
    httpd_register_uri_handler(server, &get);
    httpd_register_uri_handler(server, &post);

    running = true;
    clients = 0;
    ESP_LOGI(TAG, "hotspot %s, page %s", out->ssid, out->url);
    return true;
}

void solis_platform_portal_stop(void)
{
    if (server) {
        httpd_stop(server);
        server = NULL;
    }
    if (dns) {
        stop_dns_server(dns);
        dns = NULL;
    }
    if (ap_on) {
        esp_wifi_set_mode(WIFI_MODE_STA);
        ap_on = false;
    }
    portENTER_CRITICAL(&lock);
    memset(&submission, 0, sizeof submission);
    portEXIT_CRITICAL(&lock);
    if (running) {
        ESP_LOGI(TAG, "hotspot closed");
    }
    running = false;
    clients = 0;
}

int solis_platform_portal_clients(void)
{
    return clients;
}

bool solis_platform_portal_take(char *ssid, size_t ssid_size, char *password,
                                size_t password_size)
{
    bool got = false;
    portENTER_CRITICAL(&lock);
    if (submission.submitted) {
        strncpy(ssid, submission.ssid, ssid_size - 1);
        ssid[ssid_size - 1] = '\0';
        strncpy(password, submission.password, password_size - 1);
        password[password_size - 1] = '\0';
        memset(&submission, 0, sizeof submission);
        got = true;
    }
    portEXIT_CRITICAL(&lock);
    return got;
}
