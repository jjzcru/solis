/* solis_store.h, as the simulator implements it (store.c), including its file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "sim_platform.h"
#include "solis_store.h"

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);            \
            return 1;                                                          \
        }                                                                      \
    } while (0)

typedef struct {
    uint16_t version;
    int16_t x, y;
    char name[8];
} sample_t;

int main(void)
{
    sim_store_open(NULL); /* memory only */

    /* Missing keys report false and leave the output alone. */
    int32_t n = 123;
    CHECK(!solis_store_get_i32("counter", "taps", &n) && n == 123);

    /* Integers, overwritten in place. */
    CHECK(solis_store_set_i32("counter", "taps", 5));
    CHECK(solis_store_get_i32("counter", "taps", &n) && n == 5);
    CHECK(solis_store_set_i32("counter", "taps", -7));
    CHECK(solis_store_get_i32("counter", "taps", &n) && n == -7);

    /* Namespaces are separate. */
    CHECK(!solis_store_get_i32("face", "taps", &n));
    CHECK(solis_store_set_i32("face", "taps", 1));
    CHECK(solis_store_get_i32("counter", "taps", &n) && n == -7);

    /* One type per key, as in NVS. */
    char text[32];
    CHECK(!solis_store_get_str("counter", "taps", text, sizeof text));
    CHECK(!solis_store_set_str("counter", "taps", "nope"));

    /* Names of up to 15 characters. */
    CHECK(solis_store_set_i32("fifteen_chars_x", "fifteen_chars_y", 1));
    CHECK(!solis_store_set_i32("sixteen_chars_xx", "k", 1));
    CHECK(!solis_store_set_i32("ns", "sixteen_chars_xx", 1));
    CHECK(!solis_store_set_i32("", "k", 1));

    /* Strings, and buffers too small for them. */
    CHECK(solis_store_set_str(SOLIS_STORE_SHARED, "name", "Nyx"));
    CHECK(solis_store_get_str(SOLIS_STORE_SHARED, "name", text, sizeof text) &&
          strcmp(text, "Nyx") == 0);
    CHECK(!solis_store_get_str(SOLIS_STORE_SHARED, "name", text, 3));

    /* Blobs: a struct round-trips, and the size comes back. */
    sample_t in = {.version = 2, .x = -3, .y = 400, .name = "pet"}, out = {0};
    size_t size = sizeof out;
    CHECK(solis_store_set_blob("pet", "state", &in, sizeof in));
    CHECK(solis_store_get_blob("pet", "state", &out, &size) &&
          size == sizeof in);
    CHECK(memcmp(&in, &out, sizeof in) == 0);
    size = 2;
    CHECK(!solis_store_get_blob("pet", "state", &out, &size));

    /* Erasing, including a key that was never there. */
    CHECK(solis_store_erase("face", "taps"));
    CHECK(!solis_store_get_i32("face", "taps", &n));
    CHECK(solis_store_erase("face", "never"));

    /* A whole namespace but what's to be kept, whatever the order and type. */
    static const char *const keep[] = {"nets", "on"};
    CHECK(solis_store_set_i32("settings", "a", 1));
    CHECK(solis_store_set_blob("settings", "nets", &in, sizeof in));
    CHECK(solis_store_set_str("settings", "b", "x"));
    CHECK(solis_store_set_i32("settings", "on", 1));
    CHECK(solis_store_set_i32("settings", "c", 1));
    CHECK(solis_store_erase_ns("settings", keep, 2));
    CHECK(!solis_store_get_i32("settings", "a", &n));
    CHECK(!solis_store_get_str("settings", "b", text, sizeof text));
    CHECK(!solis_store_get_i32("settings", "c", &n));
    CHECK(solis_store_get_i32("settings", "on", &n) && n == 1);
    size = sizeof out;
    CHECK(solis_store_get_blob("settings", "nets", &out, &size) &&
          memcmp(&in, &out, sizeof in) == 0);
    CHECK(solis_store_get_i32("counter", "taps", &n) && n == -7);
    CHECK(solis_store_erase_ns("settings", NULL, 0));
    CHECK(!solis_store_get_i32("settings", "on", &n));
    CHECK(solis_store_erase_ns("never", NULL, 0));
    CHECK(!solis_store_erase_ns("sixteen_chars_xx", NULL, 0));

    /* With a file, values survive reopening; awkward strings included. */
    char path[] = "/tmp/solis-store-test-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    close(fd);
    sim_store_open(path);
    CHECK(solis_store_set_i32("counter", "taps", 42));
    CHECK(solis_store_set_str("notes", "line", "tab\there\nnew line"));
    CHECK(solis_store_set_blob("pet", "state", &in, sizeof in));
    sim_store_open(NULL);
    CHECK(!solis_store_get_i32("counter", "taps", &n)); /* memory was cleared */
    sim_store_open(path);
    CHECK(solis_store_get_i32("counter", "taps", &n) && n == 42);
    CHECK(solis_store_get_str("notes", "line", text, sizeof text) &&
          strcmp(text, "tab\there\nnew line") == 0);
    size = sizeof out;
    memset(&out, 0, sizeof out);
    CHECK(solis_store_get_blob("pet", "state", &out, &size) &&
          memcmp(&in, &out, sizeof in) == 0);
    /* Erasing everything reaches the file too, and the store still works. */
    CHECK(solis_store_erase_all());
    sim_store_open(path);
    CHECK(!solis_store_get_i32("counter", "taps", &n));
    CHECK(solis_store_set_i32("counter", "new", 7));
    sim_store_open(path);
    CHECK(!solis_store_get_i32("counter", "taps", &n));
    CHECK(!solis_store_get_str("notes", "line", text, sizeof text));
    CHECK(solis_store_get_i32("counter", "new", &n) && n == 7);
    sim_store_open(NULL);
    unlink(path);

    puts("ok");
    return 0;
}
