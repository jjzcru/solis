#pragma once

/* The setup page and its HTTP routes, shared by the board's web server and the
 * simulator's, so both serve exactly the same thing. The platform reads the
 * request and sends the reply; this decides what the reply is.
 *
 *   GET  /          the page
 *   GET  /networks  {"scanning":false,"networks":[{"ssid":"…","rssi":-50,"secure":true},…]}
 *   POST /scan      starts a scan
 *   POST /join      ssid=…&password=… (form-encoded): submits a network
 *   GET  /status    {"state":"connecting","ssid":"…"}
 *   anything else   303 to /, which is what makes phones show the page
 *                   (iOS also needs a body with the redirect)
 */

#include <stdbool.h>
#include <stddef.h>

#include "solis_platform.h"

typedef struct {
    int status;         /* 200, 303, 400 */
    const char *reason; /* "OK", "See Other", "Bad Request" */
    const char *type;   /* content type */
    const char *body;
    size_t length;
    const char *location; /* for 303, else NULL */
    /* A network submitted by POST /join, for the platform to hand over. */
    bool submitted;
    char ssid[SOLIS_WIFI_SSID_MAX + 1];
    char password[SOLIS_WIFI_PASSWORD_MAX + 1];
} solis_portal_reply_t;

/* `path` may carry a query string; `body` may be NULL. `buf` holds a generated
 * body (JSON), so it must outlive sending the reply. */
void solis_portal_handle(const char *method, const char *path, const char *body,
                         char *buf, size_t size, solis_portal_reply_t *out);

/* Decodes one field of a form-encoded body (`+` and %XX). False if it's
 * missing or doesn't fit. */
bool solis_portal_form_value(const char *body, const char *key, char *out,
                             size_t size);

/* A password for the hotspot, from `random` (any source of random numbers):
 * letters and digits that can't be mistaken for each other. */
void solis_portal_make_password(char *out, size_t length,
                                unsigned (*random)(void));
