#pragma once

/* The world's time zones, each named after a city, sorted by name. Generated:
 * see tools/timezones. */

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    const char *name;  /* as in the IANA database: "America/New_York" */
    const char *posix; /* its rule, as a POSIX TZ string */
    bool listed;       /* to choose from; the others are old names */
} solis_city_t;

extern const solis_city_t solis_cities[];
extern const size_t solis_city_count;
