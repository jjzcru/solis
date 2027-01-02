#pragma once

/* The watch's name: what it may be, and the setup hotspot called after it. Only
 * the rules; solis_settings.h keeps the name. */

#include <stdbool.h>
#include <stddef.h>

#define SOLIS_NAME_DEFAULT "Solis"
#define SOLIS_SSID_MAX 32 /* bytes, without the terminator: Wi-Fi's limit */
#define SOLIS_NAME_TAIL_MAX 4
/* Bytes. Short enough for the hotspot's name to hold all of it. */
#define SOLIS_NAME_MAX (SOLIS_SSID_MAX - 1 - SOLIS_NAME_TAIL_MAX)

/* `typed` without spaces around it or control characters, and no longer than
 * fits, in `out`, of SOLIS_NAME_MAX + 1 bytes. With nothing left, the default. */
void solis_name_clean(const char *typed, char *out);

/* The hotspot's: "Ana-416D". `tail` is what tells this watch from others with the
 * same name, so it's always whole; the name gives way. `out` has room for
 * SOLIS_SSID_MAX + 1 bytes. */
void solis_name_ssid(const char *name, const char *tail, char *out);

/* The text of a QR code that joins a WPA network. Its separators, which a name
 * may have in it, are escaped. False if it doesn't fit. */
#define SOLIS_NAME_QR_MAX (SOLIS_SSID_MAX * 2 + 64)
bool solis_name_wifi_qr(const char *ssid, const char *password, char *out,
                        size_t size);
