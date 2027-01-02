#include "solis_networks.h"

#include <stdio.h>
#include <string.h>

#define SSID_SIZE (SOLIS_WIFI_SSID_MAX + 1)
#define PASSWORD_SIZE (SOLIS_WIFI_PASSWORD_MAX + 1)

int solis_networks_find(const solis_networks_t *networks, const char *ssid)
{
    for (int i = 0; i < networks->count; i++) {
        if (strcmp(networks->list[i].ssid, ssid) == 0) {
            return i;
        }
    }
    return -1;
}

bool solis_networks_remember(solis_networks_t *networks, const char *ssid,
                             const char *password)
{
    int at = solis_networks_find(networks, ssid);
    if (at == 0 && strcmp(networks->list[0].password, password) == 0) {
        return false;
    }
    bool by_hand = at >= 0 && networks->list[at].by_hand;
    if (at < 0) {
        at = networks->count < SOLIS_WIFI_SAVED_MAX ? networks->count++
                                                    : networks->count - 1;
    }
    /* Either may be in the list itself, which is about to move. */
    char name[SSID_SIZE] = "", secret[PASSWORD_SIZE] = ""; /* all zeros */
    snprintf(name, sizeof name, "%s", ssid);
    snprintf(secret, sizeof secret, "%s", password);
    memmove(&networks->list[1], &networks->list[0],
            (size_t)at * sizeof networks->list[0]);
    memset(&networks->list[0], 0, sizeof networks->list[0]);
    memcpy(networks->list[0].ssid, name, sizeof name);
    memcpy(networks->list[0].password, secret, sizeof secret);
    networks->list[0].by_hand = by_hand;
    memset(secret, 0, sizeof secret);
    return true;
}

void solis_networks_forget(solis_networks_t *networks, int at)
{
    networks->count--;
    memmove(&networks->list[at], &networks->list[at + 1],
            (size_t)(networks->count - at) * sizeof networks->list[0]);
    memset(&networks->list[networks->count], 0, sizeof networks->list[0]);
}

int solis_networks_first(const solis_networks_t *networks)
{
    for (int i = 0; i < networks->count; i++) {
        if (!networks->list[i].by_hand) {
            return i;
        }
    }
    return -1;
}

/* Stored: the version, the count, then every place in the list, used or not:
 * the name, the password and, in version 2, whether it's by hand. */
static size_t stored_size(int version)
{
    return 2 + SOLIS_WIFI_SAVED_MAX *
                   (size_t)(SSID_SIZE + PASSWORD_SIZE + (version == 2));
}

size_t solis_networks_store(const solis_networks_t *networks,
                            unsigned char out[SOLIS_NETWORKS_STORED_MAX])
{
    int version = 1;
    for (int i = 0; i < networks->count; i++) {
        if (networks->list[i].by_hand) {
            version = 2;
        }
    }
    memset(out, 0, SOLIS_NETWORKS_STORED_MAX);
    out[0] = (unsigned char)version;
    out[1] = (unsigned char)networks->count;
    unsigned char *p = out + 2;
    for (int i = 0; i < SOLIS_WIFI_SAVED_MAX; i++) {
        if (i < networks->count) {
            memcpy(p, networks->list[i].ssid, SSID_SIZE);
            memcpy(p + SSID_SIZE, networks->list[i].password, PASSWORD_SIZE);
        }
        p += SSID_SIZE + PASSWORD_SIZE;
        if (version == 2) {
            *p++ = i < networks->count && networks->list[i].by_hand;
        }
    }
    return stored_size(version);
}

bool solis_networks_load(const unsigned char *stored, size_t size,
                         solis_networks_t *out)
{
    memset(out, 0, sizeof *out);
    int version = size >= 2 ? stored[0] : 0;
    if ((version != 1 && version != 2) || size != stored_size(version) ||
        stored[1] > SOLIS_WIFI_SAVED_MAX) {
        return false;
    }
    out->count = stored[1];
    const unsigned char *p = stored + 2;
    for (int i = 0; i < out->count; i++) {
        memcpy(out->list[i].ssid, p, SSID_SIZE - 1);
        memcpy(out->list[i].password, p + SSID_SIZE, PASSWORD_SIZE - 1);
        p += SSID_SIZE + PASSWORD_SIZE;
        if (version == 2) {
            out->list[i].by_hand = *p++ != 0;
        }
    }
    return true;
}
