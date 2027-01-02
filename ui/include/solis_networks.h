#pragma once

/* The saved Wi-Fi networks: the list, and how it's stored. Only the rules;
 * solis_settings.h keeps the list and joins what's in it. */

#include <stdbool.h>
#include <stddef.h>

#include "solis_platform.h"

#define SOLIS_WIFI_SAVED_MAX 10

typedef struct {
    int count;
    struct {
        char ssid[SOLIS_WIFI_SSID_MAX + 1];
        char password[SOLIS_WIFI_PASSWORD_MAX + 1]; /* "" for an open one */
        bool by_hand; /* joined only when asked to */
    } list[SOLIS_WIFI_SAVED_MAX]; /* the last one used first */
} solis_networks_t;

/* Its place in the list, or -1. */
int solis_networks_find(const solis_networks_t *networks, const char *ssid);
/* Puts a network first, as the last one used: a new one over the one unused for
 * longest if the list is full, one that's there keeping `by_hand`. False if
 * nothing changed. */
bool solis_networks_remember(solis_networks_t *networks, const char *ssid,
                             const char *password);
void solis_networks_forget(solis_networks_t *networks, int at);
/* The first one the watch may join by itself, or -1. */
int solis_networks_first(const solis_networks_t *networks);

/* As stored. Version 1, all that solis 1.2.0 and older know, has no `by_hand`:
 * loaded, every network is joined by itself, as it was then. It's still what's
 * written while none is by hand, so going back to an older version keeps the
 * networks; version 2 is written only when it has something to add. */
#define SOLIS_NETWORKS_STORED_MAX                                              \
    (2 + SOLIS_WIFI_SAVED_MAX *                                                \
             (SOLIS_WIFI_SSID_MAX + 1 + SOLIS_WIFI_PASSWORD_MAX + 1 + 1))
size_t solis_networks_store(const solis_networks_t *networks,
                            unsigned char out[SOLIS_NETWORKS_STORED_MAX]);
/* False, and no networks, if it's neither version. */
bool solis_networks_load(const unsigned char *stored, size_t size,
                         solis_networks_t *out);
