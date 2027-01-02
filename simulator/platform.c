#define _GNU_SOURCE /* strcasestr, on Linux */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "lvgl.h"
#include "sim_host.h"
#include "sim_platform.h"
#include "solis_chime.h"
#include "solis_log.h"
#include "solis_name.h"
#include "solis_portal.h"
#include "solis_platform.h"

/* Milliseconds since the first call. */
static uint32_t now_ms(void)
{
    static struct timespec start;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    if (start.tv_sec == 0 && start.tv_nsec == 0) {
        start = now;
    }
    return (uint32_t)((now.tv_sec - start.tv_sec) * 1000 +
                      (now.tv_nsec - start.tv_nsec) / 1000000);
}

/* solis_log.h: the same format as the board's ESP-IDF logs, coloured the same
 * way, on stderr. The time is in milliseconds, from about when it started. */
void solis_log(solis_log_level_t level, const char *tag, const char *format,
               ...)
{
    static const char letters[] = {'E', 'W', 'I', 'D'};
    static const char *const colours[] = {"\033[0;31m", "\033[0;33m",
                                          "\033[0;32m", ""};
    bool colour = isatty(fileno(stderr)) && level != SOLIS_LOG_DEBUG;

    fprintf(stderr, "%s%c (%u) %s: ", colour ? colours[level] : "",
            letters[level], (unsigned)now_ms(), tag);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fprintf(stderr, "%s\n", colour ? "\033[0m" : "");
}

const char *solis_platform_name(void)
{
    return "simulator";
}

const char *solis_platform_version(void)
{
    return SOLIS_SIM_VERSION; /* `git describe` when CMake configured */
}

/* Brightness: a black layer over the window, more opaque as brightness drops.
 * It's on LVGL's system layer, so it stays put when screens change. */
static lv_obj_t *dimmer;

static bool powered_off;

void solis_platform_power_off(void)
{
    powered_off = true;
    SOLIS_LOGI("sim", "power off");
}

bool sim_powered_off(void)
{
    return powered_off;
}

static bool screen_is_on = true;
static int brightness_now;

int sim_brightness(void)
{
    return brightness_now;
}

void solis_platform_set_screen_on(bool on)
{
    screen_is_on = on;
    SOLIS_LOGI("sim", "screen %s", on ? "on" : "off");
}

bool sim_screen_on(void)
{
    return screen_is_on;
}

void solis_platform_set_brightness(int percent)
{
    brightness_now = percent;
    if (!lv_is_initialized()) {
        return;
    }
    if (!dimmer) {
        dimmer = lv_obj_create(lv_layer_sys());
        lv_obj_remove_style_all(dimmer);
        lv_obj_set_size(dimmer, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(dimmer, lv_color_black(), 0);
        lv_obj_remove_flag(dimmer, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_move_background(dimmer); /* under the round bezel */
    }
    percent = percent < 1 ? 1 : percent > 100 ? 100 : percent;
    lv_obj_set_style_bg_opa(dimmer, (lv_opa_t)((100 - percent) * 220 / 100), 0);
}

void solis_platform_set_time_zone(const char *posix_tz)
{
    setenv("TZ", posix_tz, 1);
    tzset();
}

/* ---- the setup hotspot: the page on http://localhost:8080 ----
 *
 * There's no hotspot on a Mac, so the simulator serves the page on localhost.
 * The server is non-blocking and runs from solis_platform_portal_take, which
 * Settings calls every 250 ms: no thread, so the routes run on the UI's thread
 * like everything else in the simulator. */

#define PORTAL_PORT 8080

static struct {
    bool running;
    int listener;
    int clients;
    bool submitted;
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    char password[SOLIS_WIFI_PASSWORD_MAX + 1];
} portal = {.listener = -1};

static unsigned sim_random(void)
{
    return arc4random();
}

bool solis_platform_portal_start(const char *name, solis_portal_t *out)
{
    if (solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_OFF) {
        return false;
    }
    solis_name_ssid(name, "SIM", out->ssid);
    solis_portal_make_password(out->password, 10, sim_random);
    snprintf(out->url, sizeof out->url, "http://localhost:%d", PORTAL_PORT);

    portal = (typeof(portal)){.running = true,
                              .listener = socket(AF_INET, SOCK_STREAM, 0)};
    int yes = 1;
    setsockopt(portal.listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    struct sockaddr_in address = {.sin_family = AF_INET,
                                  .sin_port = htons(PORTAL_PORT),
                                  .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    if (portal.listener < 0 ||
        bind(portal.listener, (struct sockaddr *)&address, sizeof address) !=
            0 ||
        listen(portal.listener, 8) != 0) {
        /* Port taken (another simulator, or the tests): carry on without it. */
        SOLIS_LOGW("sim", "setup page: port %d is busy", PORTAL_PORT);
        if (portal.listener >= 0) {
            close(portal.listener);
        }
        portal.listener = -1;
    } else {
        fcntl(portal.listener, F_SETFL, O_NONBLOCK);
        SOLIS_LOGI("sim", "setup page at %s", out->url);
    }
    return true;
}

void solis_platform_portal_stop(void)
{
    if (portal.listener >= 0) {
        close(portal.listener);
    }
    memset(&portal, 0, sizeof portal);
    portal.listener = -1;
}

int solis_platform_portal_clients(void)
{
    return portal.clients;
}

/* Runs a request through the shared routes and keeps what the page submitted. */
static const solis_portal_reply_t *route(const char *method, const char *path,
                                         const char *request_body)
{
    static char buf[4096];
    static solis_portal_reply_t reply;
    solis_portal_handle(method, path, request_body, buf, sizeof buf, &reply);
    if (portal.running) {
        portal.clients = 1;
        if (reply.submitted) {
            portal.submitted = true;
            snprintf(portal.ssid, sizeof portal.ssid, "%s", reply.ssid);
            snprintf(portal.password, sizeof portal.password, "%s",
                     reply.password);
        }
    }
    memset(reply.password, 0, sizeof reply.password);
    return &reply;
}

int sim_portal_request(const char *method, const char *path,
                       const char *request_body, char *body, size_t size)
{
    const solis_portal_reply_t *reply = route(method, path, request_body);
    if (body && size) {
        snprintf(body, size, "%.*s", (int)reply->length, reply->body);
    }
    return reply->status;
}

/* A phone that hangs up mid-reply must not end the simulator with SIGPIPE.
 * macOS turns that off per socket, Linux per send. */
#ifdef SO_NOSIGPIPE
#define SEND_FLAGS 0
#else
#define SEND_FLAGS MSG_NOSIGNAL
#endif

/* One request on a freshly accepted connection; small and local, so a short
 * blocking read is fine. */
static void serve(int client)
{
    struct timeval timeout = {.tv_usec = 200000};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
#ifdef SO_NOSIGPIPE
    int yes = 1;
    setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
    static char request[8192];
    size_t n = 0;
    char *body = NULL;
    long content_length = 0;
    while (n < sizeof request - 1) {
        ssize_t got = recv(client, request + n, sizeof request - 1 - n, 0);
        if (got <= 0) {
            break;
        }
        n += (size_t)got;
        request[n] = '\0';
        char *end = strstr(request, "\r\n\r\n");
        if (end) {
            body = end + 4;
            const char *cl = strcasestr(request, "\r\nContent-Length:");
            content_length = cl ? strtol(cl + 17, NULL, 10) : 0;
            if ((long)(n - (size_t)(body - request)) >= content_length) {
                break;
            }
        }
    }
    request[n] = '\0';
    char method[8] = "", path[256] = "";
    if (!body || sscanf(request, "%7s %255s", method, path) != 2) {
        close(client);
        return;
    }
    body[content_length < (long)(n - (size_t)(body - request))
             ? content_length
             : (long)(n - (size_t)(body - request))] = '\0';
    const solis_portal_reply_t *reply = route(method, path, body);
    char head[512];
    int h = snprintf(head, sizeof head,
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: "
                     "%zu\r\nCache-Control: no-store\r\n"
                     "Connection: close\r\n%s%s%s\r\n",
                     reply->status, reply->reason, reply->type, reply->length,
                     reply->location ? "Location: " : "",
                     reply->location ? reply->location : "",
                     reply->location ? "\r\n" : "");
    send(client, head, (size_t)h, SEND_FLAGS);
    send(client, reply->body, reply->length, SEND_FLAGS);
    close(client);
}

bool solis_platform_portal_take(char *ssid, size_t ssid_size, char *password,
                                size_t password_size)
{
    if (!portal.running) {
        return false;
    }
    for (int i = 0; portal.listener >= 0 && i < 8; i++) {
        int client = accept(portal.listener, NULL, NULL);
        if (client < 0) {
            break;
        }
        int flags = fcntl(client, F_GETFL);
        fcntl(client, F_SETFL, flags & ~O_NONBLOCK);
        serve(client);
    }
    if (!portal.submitted) {
        return false;
    }
    snprintf(ssid, ssid_size, "%s", portal.ssid);
    snprintf(password, password_size, "%s", portal.password);
    memset(portal.password, 0, sizeof portal.password);
    portal.submitted = false;
    return true;
}

/* ---- sound: the computer's speakers, when there's a window ---- */

static int volume_percent = 60;
static int sounds_played;

bool solis_platform_sound_available(void)
{
    return true;
}

void solis_platform_set_volume(int percent)
{
    volume_percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

static solis_sound_t last_sound;

void solis_platform_play(solis_sound_t sound)
{
    sounds_played++;
    last_sound = sound;
    /* Tests have no window and no audio: count the sound, play nothing. */
    if (volume_percent == 0 || !sim_host_has_speakers()) {
        return;
    }
    static int16_t samples[SOLIS_CHIME_MAX_SAMPLES];
    const int count = solis_chime_samples(sound);
    for (int i = 0; i < count; i++) {
        samples[i] = (int16_t)(solis_chime_sample(sound, i) * volume_percent / 100);
    }
    sim_host_play(samples, (size_t)count, SOLIS_CHIME_RATE);
}

solis_sound_t sim_last_sound(void)
{
    return last_sound;
}

int sim_sounds_played(void)
{
    return sounds_played;
}

int sim_volume(void)
{
    return volume_percent;
}

/* ---- Wi-Fi: pretend networks ----
 *
 * "Solis Home" takes the password solis1234; "Cafe Libre" is open; the others
 * refuse every password. A scan takes 1.2 s and a join 1 s, measured on LVGL's
 * clock, so tests drive them by running timers. */

static struct {
    const char *ssid;
    int rssi;
    const char *password; /* "" open, NULL never accepts */
    bool gone, refuses;
} sim_networks[] = {
    {"Solis Home", -48, "solis1234"},
    {"Cafe Libre", -63, ""},
    {"Neighbour 5G", -72, NULL},
    {"Office Guest", -81, NULL},
};
#define SIM_NETWORK_COUNT ((int)(sizeof sim_networks / sizeof sim_networks[0]))
#define SCAN_MS 1200
#define JOIN_MS 1000

static struct {
    solis_wifi_state_t state;
    bool scanned, scanning;
    uint32_t scan_started, join_started;
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    bool join_ok;
} wifi;

static bool routers_on = true;

static bool in_range(const char *ssid)
{
    for (int i = 0; i < SIM_NETWORK_COUNT; i++) {
        if (strcmp(sim_networks[i].ssid, ssid) == 0) {
            return routers_on && !sim_networks[i].gone;
        }
    }
    return false;
}

static void check_range(void)
{
    if (wifi.state == SOLIS_WIFI_CONNECTED && !in_range(wifi.ssid)) {
        /* As on the board: it tries to rejoin, then gives up. */
        wifi.state = SOLIS_WIFI_CONNECTING;
        wifi.join_started = lv_tick_get();
    }
}

void sim_wifi_routers(bool on)
{
    routers_on = on;
    check_range();
}

void sim_wifi_network(const char *ssid, bool there)
{
    for (int i = 0; i < SIM_NETWORK_COUNT; i++) {
        if (strcmp(sim_networks[i].ssid, ssid) == 0) {
            sim_networks[i].gone = !there;
        }
    }
    check_range();
}

void sim_wifi_refuse(const char *ssid, bool refuse)
{
    for (int i = 0; i < SIM_NETWORK_COUNT; i++) {
        if (strcmp(sim_networks[i].ssid, ssid) == 0) {
            sim_networks[i].refuses = refuse;
        }
    }
}

/* `name` is kept, not copied. */
void sim_wifi_rename(const char *ssid, const char *name)
{
    for (int i = 0; i < SIM_NETWORK_COUNT; i++) {
        if (strcmp(sim_networks[i].ssid, ssid) == 0) {
            sim_networks[i].ssid = name;
            return;
        }
    }
}

void sim_wifi_signal(const char *ssid, int rssi)
{
    for (int i = 0; i < SIM_NETWORK_COUNT; i++) {
        if (strcmp(sim_networks[i].ssid, ssid) == 0) {
            sim_networks[i].rssi = rssi;
        }
    }
}

static int network_rssi(const char *ssid)
{
    for (int i = 0; i < SIM_NETWORK_COUNT; i++) {
        if (strcmp(sim_networks[i].ssid, ssid) == 0) {
            return sim_networks[i].rssi;
        }
    }
    return -90;
}

static int bars(int rssi)
{
    return rssi > -60 ? 3 : rssi > -70 ? 2 : 1;
}

/* Moves pending work along, by the time that has passed. */
static void wifi_update(void)
{
    if (wifi.scanning && lv_tick_elaps(wifi.scan_started) >= SCAN_MS) {
        wifi.scanning = false;
        wifi.scanned = true;
    }
    if (wifi.state == SOLIS_WIFI_CONNECTING &&
        lv_tick_elaps(wifi.join_started) >= JOIN_MS) {
        wifi.state = wifi.join_ok && in_range(wifi.ssid)
                         ? SOLIS_WIFI_CONNECTED
                         : SOLIS_WIFI_FAILED;
    }
}

bool solis_platform_wifi_available(void)
{
    return true;
}

void solis_platform_wifi_enable(bool on)
{
    if (on == (wifi.state != SOLIS_WIFI_OFF)) {
        return;
    }
    wifi = (typeof(wifi)){.state = on ? SOLIS_WIFI_IDLE : SOLIS_WIFI_OFF};
}

void solis_platform_wifi_scan(void)
{
    if (wifi.state == SOLIS_WIFI_OFF || wifi.scanning) {
        return;
    }
    wifi.scanning = true;
    wifi.scan_started = lv_tick_get();
}

bool solis_platform_wifi_scanning(void)
{
    wifi_update();
    return wifi.scanning;
}

int solis_platform_wifi_networks(solis_wifi_network_t *out, int max)
{
    wifi_update();
    if (wifi.state == SOLIS_WIFI_OFF || !wifi.scanned) {
        return 0;
    }
    int n = 0;
    for (int i = 0; i < SIM_NETWORK_COUNT && n < max; i++) {
        if (!in_range(sim_networks[i].ssid)) {
            continue;
        }
        snprintf(out[n].ssid, sizeof out[n].ssid, "%s", sim_networks[i].ssid);
        out[n].rssi = sim_networks[i].rssi;
        out[n].secure =
            !sim_networks[i].password || sim_networks[i].password[0];
        n++;
    }
    /* Strongest first. */
    for (int i = 1; i < n; i++) {
        for (int k = i; k > 0 && out[k].rssi > out[k - 1].rssi; k--) {
            solis_wifi_network_t other = out[k];
            out[k] = out[k - 1];
            out[k - 1] = other;
        }
    }
    return n;
}

void solis_platform_wifi_connect(const char *ssid, const char *password)
{
    if (wifi.state == SOLIS_WIFI_OFF) {
        return;
    }
    snprintf(wifi.ssid, sizeof wifi.ssid, "%s", ssid);
    wifi.join_ok = false;
    for (int i = 0; i < SIM_NETWORK_COUNT; i++) {
        if (strcmp(sim_networks[i].ssid, ssid) == 0 &&
            sim_networks[i].password && !sim_networks[i].refuses) {
            wifi.join_ok =
                strcmp(sim_networks[i].password, password ? password : "") == 0;
        }
    }
    wifi.scanning = false;
    wifi.state = SOLIS_WIFI_CONNECTING;
    wifi.join_started = lv_tick_get();
}

void solis_platform_wifi_disconnect(void)
{
    if (wifi.state != SOLIS_WIFI_OFF) {
        wifi.state = SOLIS_WIFI_IDLE;
        wifi.ssid[0] = '\0';
    }
}

solis_wifi_state_t solis_platform_wifi_state(char *ssid, size_t size)
{
    wifi_update();
    if (ssid && size) {
        snprintf(ssid, size, "%s",
                 wifi.state == SOLIS_WIFI_OFF ? "" : wifi.ssid);
    }
    return wifi.state;
}

/* Made-up addresses: the IPv6 one is long, to check that it fits. */
void solis_platform_network(solis_network_info_t *out)
{
    bool connected = solis_platform_wifi_state(NULL, 0) == SOLIS_WIFI_CONNECTED;
    *out = (solis_network_info_t){.mac = "02:53:4F:4C:49:53"};
    if (connected) {
        snprintf(out->ipv4, sizeof out->ipv4, "192.168.100.142");
        snprintf(out->ipv6, sizeof out->ipv6,
                 "2001:db8:85a3:8d3:1319:8a2e:3a70:7348");
        out->rssi = network_rssi(wifi.ssid);
    }
}

bool solis_platform_storage(solis_storage_t *out)
{
    *out = (solis_storage_t){.firmware = 1792, .firmware_max = 8128,
                             .saved = 4, .saved_max = 24,
                             .updates = 8128, .files = 16384,
                             .total = 32768};
    return true;
}

/* ---- battery: the C key plugs the charger in and out ----
 *
 * While plugged in it gains 1% every 2 s, up to full. */

#define CHARGE_STEP_MS 2000

static struct {
    int percent;
    bool plugged, charging;
    bool key_was_down;
    uint32_t stepped_at;
} battery = {.percent = 80};

static int64_t clock_ahead;
static bool clock_set = true;

void sim_battery(int percent, bool plugged, bool charging)
{
    battery.percent = percent;
    battery.plugged = plugged;
    battery.charging = charging;
    battery.stepped_at = lv_tick_get();
}

void sim_clock(int64_t ahead_s, bool set)
{
    clock_ahead = ahead_s;
    clock_set = set;
}

bool solis_platform_clock(int64_t *epoch)
{
    *epoch = time(NULL) + clock_ahead;
    return clock_set;
}

void solis_platform_set_clock(int64_t epoch)
{
    clock_ahead = epoch - time(NULL);
    clock_set = true;
}

static bool time_auto_now;

void solis_platform_set_time_auto(bool on)
{
    time_auto_now = on;
}

bool sim_time_auto(void)
{
    return time_auto_now;
}

/* Looking up the time zone: a second, and no server. */
static struct {
    bool overridden, asked;
    const char *city;
    uint32_t asked_at;
    int count;
} zone;

void sim_time_zone(const char *city)
{
    zone.overridden = true;
    zone.city = city;
}

int sim_time_zone_lookups(void)
{
    return zone.count;
}

void solis_platform_time_zone_find(void)
{
    zone.asked = true;
    zone.asked_at = lv_tick_get();
    zone.count++;
}

solis_lookup_t solis_platform_time_zone_found(char *city, size_t size)
{
    city[0] = '\0';
    if (!zone.asked) {
        return SOLIS_LOOKUP_NONE;
    }
    if (lv_tick_elaps(zone.asked_at) < 1000) {
        return SOLIS_LOOKUP_RUNNING;
    }
    if (zone.overridden) {
        snprintf(city, size, "%s", zone.city ? zone.city : "");
        return zone.city ? SOLIS_LOOKUP_FOUND : SOLIS_LOOKUP_FAILED;
    }
    char path[256];
    ssize_t n = readlink("/etc/localtime", path, sizeof path - 1);
    path[n > 0 ? n : 0] = '\0';
    const char *name = strstr(path, "zoneinfo/");
    if (!name) {
        return SOLIS_LOOKUP_FAILED;
    }
    snprintf(city, size, "%s", name + strlen("zoneinfo/"));
    return SOLIS_LOOKUP_FOUND;
}

void sim_battery_poll(void)
{
    bool down = sim_host_keys().cable;
    if (down && !battery.key_was_down) {
        sim_battery(battery.percent, !battery.plugged,
                    !battery.plugged && battery.percent < 100);
        SOLIS_LOGI("sim", "charger %s", battery.plugged ? "in" : "out");
    }
    battery.key_was_down = down;
    if (battery.charging &&
        lv_tick_elaps(battery.stepped_at) >= CHARGE_STEP_MS) {
        battery.stepped_at = lv_tick_get();
        battery.charging = ++battery.percent < 100;
    }
}

void solis_platform_status(solis_status_t *out)
{
    int64_t epoch;
    out->time_valid = solis_platform_clock(&epoch);
    time_t now = (time_t)epoch;
    struct tm local;
    localtime_r(&now, &local);
    out->hour = local.tm_hour;
    out->minute = local.tm_min;
    out->battery_percent = battery.percent;
    out->charging = battery.charging;
    out->plugged = battery.plugged;
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
    out->wifi_level = state == SOLIS_WIFI_OFF         ? -1
                      : state == SOLIS_WIFI_CONNECTED ? bars(network_rssi(ssid))
                                                      : 0;
}

bool solis_platform_memory(uint32_t *free_kb, uint32_t *total_kb)
{
    (void)free_kb;
    (void)total_kb;
    return false; /* the Mac's memory says nothing about the board's */
}

/* ---- motion: the keyboard tilts and spins a pretend watch ----
 *
 *   arrow keys   tilt that edge down (up to 35 degrees; released, it levels out)
 *   Q / E        spin counterclockwise / clockwise
 *   space        a jolt
 *
 * The readings are computed from the pretend watch's angles, the way a real
 * accelerometer (gravity) and gyroscope (rate of turn) would report them. */

#define MAX_TILT_DEG 35.0f
#define TILT_SPEED_DEG_S 140.0f
#define SPIN_DPS 420.0f
#define DEG (3.14159265f / 180.0f)

static const solis_motion_t *override;
static solis_motion_t override_value;

void sim_motion_override(const solis_motion_t *motion)
{
    if (motion) {
        override_value = *motion;
        override = &override_value;
    } else {
        override = NULL;
    }
}

static float approach(float value, float target, float max_step)
{
    if (value < target) {
        return value + max_step < target ? value + max_step : target;
    }
    return value - max_step > target ? value - max_step : target;
}

bool solis_platform_motion(solis_motion_t *out)
{
    if (override) {
        *out = *override;
        return true;
    }

    static float tilt_right; /* degrees; positive = right edge down */
    static float tilt_down;  /* degrees; positive = bottom edge down */
    static uint32_t last_ms;
    static bool was_jolting;

    uint32_t now = now_ms();
    float dt = last_ms ? (float)(now - last_ms) / 1000.0f : 0.0f;
    last_ms = now;

    sim_keys_t keys = sim_host_keys();

    /* R: the arm hanging down, the screen facing sideways (bottom edge down).
     * Letting go is raising the watch to look at it (raise to wake). */
    if (keys.arm_down) {
        *out = (solis_motion_t){.ay = -1.0f};
        return true;
    }

    float target_right = (keys.right - keys.left) * MAX_TILT_DEG;
    float target_down = (keys.down - keys.up) * MAX_TILT_DEG;
    float prev_right = tilt_right, prev_down = tilt_down;
    tilt_right = approach(tilt_right, target_right, TILT_SPEED_DEG_S * dt);
    tilt_down = approach(tilt_down, target_down, TILT_SPEED_DEG_S * dt);

    /* Gravity, as the accelerometer feels it: the reaction pushing up. */
    out->ax = -sinf(tilt_right * DEG);
    out->ay = -sinf(tilt_down * DEG);
    out->az = cosf(tilt_right * DEG) * cosf(tilt_down * DEG);

    /* Rates of turn: right edge going down turns around +y, bottom edge going down around -x. */
    out->gy = dt > 0 ? (tilt_right - prev_right) / dt : 0.0f;
    out->gx = dt > 0 ? -(tilt_down - prev_down) / dt : 0.0f;
    out->gz = (keys.spin_left - keys.spin_right) * SPIN_DPS;

    /* Space: one sharp sideways knock per press. */
    if (keys.jolt && !was_jolting) {
        out->ax += 2.5f;
        out->ay -= 1.5f;
    }
    was_jolting = keys.jolt;
    return true;
}

/* ---- updates: pretend ones ----
 *
 * A check takes 1.5 s and an installation 5 s, on LVGL's clock. */

static struct {
    solis_update_t now;
    solis_update_info_t offered;
    bool offers, from_mac, fails;
    uint32_t since;
    int checks, kept, restarts;
} updates;

void sim_update(const char *version, bool from_mac)
{
    updates.offers = version != NULL;
    updates.from_mac = from_mac;
    updates.offered = (solis_update_info_t){.size = 1900000,
                                            .notes = "Pretend news."};
    snprintf(updates.offered.version, sizeof updates.offered.version, "%s",
             version ? version : "");
}

void sim_update_fails(bool fails)
{
    updates.fails = fails;
}

int sim_update_checks(void)
{
    return updates.checks;
}

int sim_update_kept(void)
{
    return updates.kept;
}

int sim_restarts(void)
{
    return updates.restarts;
}

void solis_platform_update_check(const char *version)
{
    updates.checks++;
    updates.now = (solis_update_t){.state = SOLIS_UPDATE_CHECKING};
    updates.since = lv_tick_get();
    if (updates.offers && !updates.from_mac &&
        !solis_update_is_newer(updates.offered.version, version)) {
        updates.offers = false;
    }
}

void solis_platform_update_install(void)
{
    updates.now.state = SOLIS_UPDATE_INSTALLING;
    updates.now.percent = 0;
    updates.since = lv_tick_get();
}

void solis_platform_update(solis_update_t *out)
{
    uint32_t elapsed = lv_tick_elaps(updates.since);
    if (updates.now.state == SOLIS_UPDATE_CHECKING && elapsed >= 1500) {
        updates.now.state = updates.fails    ? SOLIS_UPDATE_CHECK_FAILED
                            : updates.offers ? SOLIS_UPDATE_AVAILABLE
                                             : SOLIS_UPDATE_CURRENT;
        if (updates.now.state == SOLIS_UPDATE_AVAILABLE) {
            updates.now.info = updates.offered;
            updates.now.from_mac = updates.from_mac;
        }
    } else if (updates.now.state == SOLIS_UPDATE_INSTALLING) {
        updates.now.percent = (int)(elapsed >= 5000 ? 100 : elapsed / 50);
        if (updates.fails && elapsed >= 2500) {
            updates.now.state = SOLIS_UPDATE_INSTALL_FAILED;
        } else if (elapsed >= 5000) {
            updates.now.state = SOLIS_UPDATE_INSTALLED;
        }
    }
    *out = updates.now;
}

void solis_platform_update_keep(void)
{
    updates.kept++;
}

/* Nothing restarts here: for the updates it's as if the new version had just
 * started. The simulator with a window starts itself again (main.c). */
void solis_platform_restart(void)
{
    updates.restarts++;
    updates.now = (solis_update_t){0};
    updates.offers = false;
}
