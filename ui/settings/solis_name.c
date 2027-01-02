#include "solis_name.h"

#include <stdio.h>
#include <string.h>

/* The most of `s` that fits in `max` bytes without cutting a UTF-8 character. */
static size_t fits(const char *s, size_t max)
{
    size_t n = strlen(s);
    if (n <= max) {
        return n;
    }
    n = max;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) {
        n--; /* s[n] continues a character: leave all of it out */
    }
    return n;
}

static size_t trim_end(char *s, size_t n)
{
    while (n > 0 && s[n - 1] == ' ') {
        n--;
    }
    s[n] = '\0';
    return n;
}

void solis_name_clean(const char *typed, char *out)
{
    char kept[SOLIS_NAME_MAX * 2 + 1];
    size_t n = 0;
    for (const char *p = typed; *p && n < sizeof kept - 1; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < 0x20 || c == 0x7F || (c == ' ' && n == 0)) {
            continue;
        }
        kept[n++] = (char)c;
    }
    kept[n] = '\0';
    n = fits(kept, SOLIS_NAME_MAX);
    memcpy(out, kept, n);
    if (trim_end(out, n) == 0) {
        strcpy(out, SOLIS_NAME_DEFAULT);
    }
}

void solis_name_ssid(const char *name, const char *tail, char *out)
{
    size_t tail_length = strlen(tail);
    if (tail_length > SOLIS_NAME_TAIL_MAX) {
        tail += tail_length - SOLIS_NAME_TAIL_MAX;
        tail_length = SOLIS_NAME_TAIL_MAX;
    }
    size_t n = fits(name, SOLIS_SSID_MAX - 1 - tail_length);
    snprintf(out, SOLIS_SSID_MAX + 1, "%.*s-%s", (int)n, name, tail);
}

static bool add(char *out, size_t size, size_t *n, const char *s, bool escape)
{
    for (; *s; s++) {
        bool special = escape && strchr("\\;,:\"", *s);
        if (*n + special + 1 >= size) {
            return false;
        }
        if (special) {
            out[(*n)++] = '\\';
        }
        out[(*n)++] = *s;
    }
    out[*n] = '\0';
    return true;
}

bool solis_name_wifi_qr(const char *ssid, const char *password, char *out,
                        size_t size)
{
    size_t n = 0;
    return add(out, size, &n, "WIFI:T:WPA;S:", false) &&
           add(out, size, &n, ssid, true) && add(out, size, &n, ";P:", false) &&
           add(out, size, &n, password, true) && add(out, size, &n, ";;", false);
}
