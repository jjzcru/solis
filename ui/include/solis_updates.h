#pragma once

/*
 * New versions of Solis, over Wi-Fi: when to look for one, and what goes with
 * installing it. The platform finds and installs it (solis_platform.h);
 * Settings -> General -> Software Update shows it. Nothing is installed until
 * the user asks.
 */

#include <stdbool.h>

#include "solis_platform.h"

#define SOLIS_UPDATES_NS "updates"
#define SOLIS_UPDATES_MIN_BATTERY 20 /* percent, off the charger */
#define SOLIS_UPDATES_FIRST_MS (60 * 1000) /* after starting */
#define SOLIS_UPDATES_EVERY_MS (24 * 60 * 60 * 1000)
#define SOLIS_UPDATES_RETRY_MS (60 * 60 * 1000)
/* A new version that runs this long is kept; one that crashes before it is
 * replaced by the version before. */
#define SOLIS_UPDATES_KEEP_MS (15 * 1000)

void solis_updates_start(void);
void solis_updates_stop(void);

/* The release this is: "1.2.0". */
const char *solis_updates_version(void);

/* Whether it looks once a day. On by default. */
bool solis_updates_auto(void);
void solis_updates_set_auto(bool on);

bool solis_updates_online(void);
void solis_updates_check(void);

bool solis_updates_available(void);
/* Enough charge to install, or on the charger. */
bool solis_updates_enough_battery(void);
/* Downloads and installs it, then restarts. */
void solis_updates_install(void);
