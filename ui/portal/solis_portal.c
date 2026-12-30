#include "solis_portal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The page, from page.html (embedded by embed.cmake). */
extern const char solis_portal_page[];
extern const unsigned solis_portal_page_size;

static const char redirect_body[] = "Redirecting to the Solis setup page";

/* Appends `s` as a JSON string: quotes, backslashes and control characters escaped. */
static size_t json_string(char *out, size_t size, size_t n, const char *s)
{
    n += (size_t)snprintf(out + n, n < size ? size - n : 0, "\"");
    for (; *s && n < size; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            n += (size_t)snprintf(out + n, size - n, "\\%c", c);
        } else if (c < 0x20) {
            n += (size_t)snprintf(out + n, size - n, "\\u%04x", c);
        } else {
            out[n++] = (char)c;
            if (n < size) {
                out[n] = '\0';
            }
        }
    }
    n += (size_t)snprintf(out + n, n < size ? size - n : 0, "\"");
    return n;
}

static int hex(char c)
{
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
}

bool solis_portal_form_value(const char *body, const char *key, char *out,
                             size_t size)
{
    size_t key_length = strlen(key);
    for (const char *p = body; p && *p;) {
        const char *end = strchr(p, '&');
        if (!end) {
            end = p + strlen(p);
        }
        if ((size_t)(end - p) > key_length &&
            strncmp(p, key, key_length) == 0 && p[key_length] == '=') {
            size_t n = 0;
            for (const char *v = p + key_length + 1; v < end; v++) {
                char c = *v;
                if (c == '+') {
                    c = ' ';
                } else if (c == '%' && v + 2 < end && hex(v[1]) >= 0 &&
                           hex(v[2]) >= 0) {
                    c = (char)(hex(v[1]) * 16 + hex(v[2]));
                    v += 2;
                }
                if (n + 1 >= size) {
                    return false;
                }
                out[n++] = c;
            }
            out[n] = '\0';
            return true;
        }
        p = *end ? end + 1 : end;
    }
    return false;
}

void solis_portal_make_password(char *out, size_t length,
                                unsigned (*random)(void))
{
    static const char letters[] =
        "abcdefghjkmnpqrstuvwxyz23456789"; /* no 0/o, 1/l/i */
    for (size_t i = 0; i < length; i++) {
        out[i] = letters[random() % (sizeof letters - 1)];
    }
    out[length] = '\0';
}

static const char *state_name(solis_wifi_state_t state)
{
    switch (state) {
    case SOLIS_WIFI_OFF:
        return "off";
    case SOLIS_WIFI_CONNECTING:
        return "connecting";
    case SOLIS_WIFI_CONNECTED:
        return "connected";
    case SOLIS_WIFI_FAILED:
        return "failed";
    default:
        return "idle";
    }
}

static void json_reply(solis_portal_reply_t *out, int status,
                       const char *reason, const char *buf, size_t n)
{
    out->status = status;
    out->reason = reason;
    out->type = "application/json";
    out->body = buf;
    out->length = n;
}

void solis_portal_handle(const char *method, const char *path, const char *body,
                         char *buf, size_t size, solis_portal_reply_t *out)
{
    memset(out, 0, sizeof *out);
    /* The path without its query string. */
    char route[32];
    size_t r = strcspn(path, "?");
    snprintf(route, sizeof route, "%.*s",
             (int)(r < sizeof route ? r : sizeof route - 1), path);
    bool get = strcmp(method, "GET") == 0, post = strcmp(method, "POST") == 0;

    if (get && (strcmp(route, "/") == 0 || strcmp(route, "/index.html") == 0)) {
        out->status = 200;
        out->reason = "OK";
        out->type = "text/html; charset=utf-8";
        out->body = solis_portal_page;
        out->length = solis_portal_page_size;
        return;
    }
    if (get && strcmp(route, "/networks") == 0) {
        solis_wifi_network_t found[16];
        int count = solis_platform_wifi_networks(found, 16);
        size_t n =
            (size_t)snprintf(buf, size, "{\"scanning\":%s,\"networks\":[",
                             solis_platform_wifi_scanning() ? "true" : "false");
        for (int i = 0; i < count && n < size; i++) {
            n += (size_t)snprintf(buf + n, size - n,
                                  "%s{\"ssid\":", i ? "," : "");
            n = json_string(buf, size, n, found[i].ssid);
            if (n < size) {
                n += (size_t)snprintf(
                    buf + n, size - n, ",\"rssi\":%d,\"secure\":%s}",
                    found[i].rssi, found[i].secure ? "true" : "false");
            }
        }
        if (n < size) {
            n += (size_t)snprintf(buf + n, size - n, "]}");
        }
        json_reply(out, 200, "OK", buf, n < size ? n : size - 1);
        return;
    }
    if (post && strcmp(route, "/scan") == 0) {
        solis_platform_wifi_scan();
        json_reply(out, 200, "OK", buf,
                   (size_t)snprintf(buf, size, "{\"ok\":true}"));
        return;
    }
    if (get && strcmp(route, "/status") == 0) {
        char ssid[SOLIS_WIFI_SSID_MAX + 1] = "";
        solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
        size_t n = (size_t)snprintf(
            buf, size, "{\"state\":\"%s\",\"ssid\":", state_name(state));
        n = json_string(buf, size, n, ssid);
        if (n < size) {
            n += (size_t)snprintf(buf + n, size - n, "}");
        }
        json_reply(out, 200, "OK", buf, n < size ? n : size - 1);
        return;
    }
    if (post && strcmp(route, "/join") == 0) {
        const char *error = NULL;
        if (!body ||
            !solis_portal_form_value(body, "ssid", out->ssid,
                                     sizeof out->ssid) ||
            !out->ssid[0]) {
            error = "Choose a network (1 to 32 characters).";
        } else if (!solis_portal_form_value(body, "password", out->password,
                                            sizeof out->password)) {
            out->password[0] = '\0'; /* none: an open network */
        }
        size_t length = strlen(out->password);
        if (!error && length > 0 && (length < 8 || length > 63)) {
            error = "Wi-Fi passwords have 8 to 63 characters.";
        }
        if (error) {
            memset(out->password, 0, sizeof out->password);
            out->ssid[0] = '\0';
            json_reply(
                out, 400, "Bad Request", buf,
                (size_t)snprintf(buf, size, "{\"error\":\"%s\"}", error));
            return;
        }
        out->submitted = true;
        json_reply(out, 200, "OK", buf,
                   (size_t)snprintf(buf, size, "{\"ok\":true}"));
        return;
    }
    /* Anything else, including phones checking for a captive portal
     * (captive.apple.com, connectivitycheck.gstatic.com/generate_204): send
     * them to the page. */
    out->status = 303;
    out->reason = "See Other";
    out->type = "text/plain";
    out->location = "/";
    out->body = redirect_body;
    out->length = sizeof redirect_body - 1;
}
