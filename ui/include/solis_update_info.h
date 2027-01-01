#pragma once

/* What a new version is: a short text file published beside the firmware (and
 * sent by the Mac), one "name value" per line. tools/update/manifest.py writes
 * it. Nothing here draws or connects: simulator/test_update.c tests it. */

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char version[32];   /* "1.2.0"; from the Mac, as git describes it */
    char build[17];     /* which build exactly: 16 hex digits */
    uint32_t size;      /* of the firmware, in bytes */
    char sha256[65];    /* of the firmware, in hex */
    char notes[201];    /* what's new, one line; may be empty */
} solis_update_info_t;

/* False if anything needed is missing or isn't what it should be: the text comes
 * from outside. Lines it doesn't know are skipped. */
bool solis_update_parse(const char *text, solis_update_info_t *out);

/* Whether release `version` is after `current`, both like "1.2.0". False if
 * either isn't. */
bool solis_update_is_newer(const char *version, const char *current);
