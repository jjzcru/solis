/* The saved Wi-Fi networks (solis_networks.h), and loading what 1.2.0 stored. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "solis_networks.h"

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);            \
            return 1;                                                          \
        }                                                                      \
    } while (0)

/* What 1.2.0 wrote to settings/wifi_nets, copied from it. */
typedef struct {
    uint8_t version, count;
    struct {
        char ssid[33];
        char password[65];
    } list[10];
} old_networks_t;
_Static_assert(sizeof(old_networks_t) == 982, "as 1.2.0 had it");

static unsigned char stored[SOLIS_NETWORKS_STORED_MAX];

static bool is(const solis_networks_t *n, int i, const char *ssid,
               const char *password, bool by_hand)
{
    return strcmp(n->list[i].ssid, ssid) == 0 &&
           strcmp(n->list[i].password, password) == 0 &&
           n->list[i].by_hand == by_hand;
}

static int test_list(void)
{
    solis_networks_t n = {0};
    CHECK(solis_networks_first(&n) == -1 && solis_networks_find(&n, "a") == -1);
    CHECK(solis_networks_remember(&n, "a", "pass-a"));
    CHECK(!solis_networks_remember(&n, "a", "pass-a")); /* as it was */
    CHECK(solis_networks_remember(&n, "b", ""));
    CHECK(n.count == 2 && is(&n, 0, "b", "", false) &&
          is(&n, 1, "a", "pass-a", false));
    /* By hand stays when it's used again, or its password changes. */
    n.list[1].by_hand = true;
    CHECK(solis_networks_first(&n) == 0);
    CHECK(solis_networks_remember(&n, n.list[1].ssid, n.list[1].password));
    CHECK(n.count == 2 && is(&n, 0, "a", "pass-a", true) &&
          is(&n, 1, "b", "", false));
    CHECK(solis_networks_first(&n) == 1);
    CHECK(solis_networks_remember(&n, "a", "changed"));
    CHECK(n.count == 2 && is(&n, 0, "a", "changed", true));
    /* Full: a new one takes the last one's place, and not its by hand. */
    solis_networks_forget(&n, 1);
    CHECK(n.count == 1 && is(&n, 0, "a", "changed", true));
    CHECK(solis_networks_first(&n) == -1);
    char name[8];
    for (int i = 1; i < SOLIS_WIFI_SAVED_MAX; i++) {
        snprintf(name, sizeof name, "n%d", i);
        CHECK(solis_networks_remember(&n, name, "password"));
    }
    CHECK(n.count == SOLIS_WIFI_SAVED_MAX &&
          is(&n, SOLIS_WIFI_SAVED_MAX - 1, "a", "changed", true));
    CHECK(solis_networks_remember(&n, "new", "password"));
    CHECK(n.count == SOLIS_WIFI_SAVED_MAX && is(&n, 0, "new", "password", false));
    CHECK(solis_networks_find(&n, "a") == -1);
    CHECK(is(&n, SOLIS_WIFI_SAVED_MAX - 1, "n1", "password", false));
    /* Forgotten from the front, the others move up. */
    solis_networks_forget(&n, 0);
    CHECK(n.count == SOLIS_WIFI_SAVED_MAX - 1 &&
          solis_networks_find(&n, "new") == -1 &&
          is(&n, 0, "n9", "password", false) &&
          is(&n, SOLIS_WIFI_SAVED_MAX - 2, "n1", "password", false));
    return 0;
}

static int test_old(void)
{
    /* A full list, with names and passwords as long as they get. */
    old_networks_t old = {.version = 1, .count = 10};
    for (int i = 0; i < 10; i++) {
        memset(old.list[i].ssid, 'a' + i, 32);
        memset(old.list[i].password, 'A' + i, 64);
    }
    strcpy(old.list[3].ssid, "Cafe Libre");
    old.list[3].password[0] = '\0'; /* open */
    solis_networks_t n;
    CHECK(solis_networks_load((unsigned char *)&old, sizeof old, &n));
    CHECK(n.count == 10 && solis_networks_first(&n) == 0);
    for (int i = 0; i < 10; i++) {
        CHECK(is(&n, i, old.list[i].ssid, old.list[i].password, false));
    }
    /* Stored again, it's what 1.2.0 would load. */
    memset(old.list[3].password, 0, 65);
    size_t size = solis_networks_store(&n, stored);
    CHECK(size == sizeof old);
    old_networks_t *back = (old_networks_t *)stored;
    CHECK(back->version == 1 && back->count == 10);
    for (int i = 0; i < 10; i++) {
        CHECK(strcmp(back->list[i].ssid, old.list[i].ssid) == 0);
        CHECK(strcmp(back->list[i].password, old.list[i].password) == 0);
    }
    return 0;
}

static int test_new(void)
{
    solis_networks_t n = {0}, back;
    solis_networks_remember(&n, "a", "pass-a");
    solis_networks_remember(&n, "b", "pass-b");
    solis_networks_remember(&n, "c", "");
    n.list[1].by_hand = true;
    size_t size = solis_networks_store(&n, stored);
    CHECK(size == SOLIS_NETWORKS_STORED_MAX && stored[0] == 2);
    CHECK(solis_networks_load(stored, size, &back));
    CHECK(memcmp(&n, &back, sizeof n) == 0);
    /* None: still a list. */
    n = (solis_networks_t){0};
    size = solis_networks_store(&n, stored);
    CHECK(solis_networks_load(stored, size, &back) && back.count == 0);
    return 0;
}

static int test_broken(void)
{
    solis_networks_t n = {0}, back;
    solis_networks_remember(&n, "a", "pass-a");
    size_t size = solis_networks_store(&n, stored);
    CHECK(!solis_networks_load(stored, size - 1, &back) && back.count == 0);
    CHECK(!solis_networks_load(stored, 0, &back));
    stored[1] = SOLIS_WIFI_SAVED_MAX + 1;
    CHECK(!solis_networks_load(stored, size, &back) && back.count == 0);
    stored[1] = 1;
    stored[0] = 3; /* from a newer version */
    CHECK(!solis_networks_load(stored, size, &back) && back.count == 0);
    /* No end to the strings. */
    stored[0] = 1;
    memset(stored + 2, 'x', size - 2);
    CHECK(solis_networks_load(stored, size, &back));
    CHECK(strlen(back.list[0].ssid) == 32 &&
          strlen(back.list[0].password) == 64);
    return 0;
}

int main(void)
{
    if (test_list() || test_old() || test_new() || test_broken()) {
        return 1;
    }
    puts("ok");
    return 0;
}
