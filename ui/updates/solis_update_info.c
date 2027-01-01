#include "solis_update_info.h"

#include <stdlib.h>
#include <string.h>

#define MAX_SIZE (32u * 1024 * 1024)

/* The rest of the line that starts with `name` and a space. False if there's no
 * such line, or its value is empty or too long. */
static bool value_of(const char *text, const char *name, char *out, size_t size)
{
    size_t name_length = strlen(name);
    while (*text) {
        size_t line = strcspn(text, "\r\n");
        if (line > name_length && text[name_length] == ' ' &&
            strncmp(text, name, name_length) == 0) {
            size_t n = line - name_length - 1;
            if (n == 0 || n >= size) {
                return false;
            }
            memcpy(out, text + name_length + 1, n);
            out[n] = '\0';
            return true;
        }
        text += line;
        text += strspn(text, "\r\n");
    }
    return false;
}

static bool is_hex(const char *s, size_t length)
{
    return strlen(s) == length && strspn(s, "0123456789abcdef") == length;
}

/* Only what's shown as it should be: no control characters. */
static bool is_printable(const char *s)
{
    for (; *s; s++) {
        if ((unsigned char)*s < ' ' || *s == 0x7F) {
            return false;
        }
    }
    return true;
}

bool solis_update_parse(const char *text, solis_update_info_t *out)
{
    solis_update_info_t info = {0};
    char size[12];
    if (!value_of(text, "version", info.version, sizeof info.version) ||
        !is_printable(info.version) ||
        !value_of(text, "build", info.build, sizeof info.build) ||
        !is_hex(info.build, sizeof info.build - 1) ||
        !value_of(text, "sha256", info.sha256, sizeof info.sha256) ||
        !is_hex(info.sha256, sizeof info.sha256 - 1) ||
        !value_of(text, "size", size, sizeof size) ||
        strspn(size, "0123456789") != strlen(size)) {
        return false;
    }
    unsigned long long bytes = strtoull(size, NULL, 10);
    if (bytes == 0 || bytes > MAX_SIZE) {
        return false;
    }
    info.size = (uint32_t)bytes;
    if (!value_of(text, "notes", info.notes, sizeof info.notes) ||
        !is_printable(info.notes)) {
        info.notes[0] = '\0'; /* the update is good without them */
    }
    *out = info;
    return true;
}

static bool numbers(const char *version, int out[3])
{
    for (int i = 0; i < 3; i++) {
        size_t digits = strspn(version, "0123456789");
        if (digits == 0 || digits > 5) {
            return false;
        }
        out[i] = atoi(version);
        version += digits;
        if (*version != (i < 2 ? '.' : '\0')) {
            return false;
        }
        version++;
    }
    return true;
}

bool solis_update_is_newer(const char *version, const char *current)
{
    int a[3], b[3];
    if (!numbers(version, a) || !numbers(current, b)) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        if (a[i] != b[i]) {
            return a[i] > b[i];
        }
    }
    return false;
}
