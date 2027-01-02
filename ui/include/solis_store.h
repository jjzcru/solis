#pragma once

/*
 * Persistent key-value storage, kept across closing an app and across reboots.
 *
 *   int32_t taps = 0;
 *   solis_store_get_i32("counter", "taps", &taps);   // false (and taps unchanged) if never saved
 *   solis_store_set_i32("counter", "taps", taps);
 *
 * Values live in namespaces. By convention each app writes only to its own
 * namespace, named after its id ("counter"), and can read anyone's: Face reads
 * "counter"/"taps" to show the count. SOLIS_STORE_SHARED is for values no single
 * app owns.
 *
 * Namespaces and keys are at most 15 characters (NVS's limit on the board).
 * A key holds one type; reading it as another type fails.
 *
 * Flash wears out with writes, so save when something meaningful happens (an
 * app pausing or closing, a setting changing), not on every frame or tap.
 *
 * Board: NVS, ESP-IDF's key-value store in flash. Simulator: a text file in the
 * build directory. Tests: memory only.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SOLIS_STORE_SHARED "shared"
#define SOLIS_STORE_NAME_MAX 15

bool solis_store_get_i32(const char *ns, const char *key, int32_t *out);
bool solis_store_set_i32(const char *ns, const char *key, int32_t value);

/* Strings: `size` is the buffer's size; fails if the stored string doesn't fit. */
bool solis_store_get_str(const char *ns, const char *key, char *out,
                         size_t size);
bool solis_store_set_str(const char *ns, const char *key, const char *value);

/* Raw bytes, for small structs. `*size` is the buffer's size on the way in and
 * the stored size on the way out. Put a version number in the struct so a later
 * layout can recognise old saves. */
bool solis_store_get_blob(const char *ns, const char *key, void *out,
                          size_t *size);
bool solis_store_set_blob(const char *ns, const char *key, const void *value,
                          size_t size);

/* Removes a key. True if it's gone (including if it never existed). */
bool solis_store_erase(const char *ns, const char *key);

/* Removes every key in a namespace but the `count` named in `keep` (may be NULL
 * with 0). True if they're gone. */
bool solis_store_erase_ns(const char *ns, const char *const *keep,
                          size_t count);
/* Removes everything there is, in every namespace: the watch as it was new. The
 * store works afterwards. */
bool solis_store_erase_all(void);
