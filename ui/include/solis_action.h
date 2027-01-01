#pragma once

/* What holding BOOT does, as an iPhone's Action Button: nothing until chosen in
 * Settings -> Action Button (solis_settings_action). The open app's own use of
 * the button comes first. */

#include <stddef.h>

typedef struct {
    const char *id; /* as saved; an app's is "app:" and its id */
    const char *name;
    const char *icon;
} solis_action_t;

/* The ones to choose from: nothing, the switches, then each app. */
size_t solis_action_count(void);
solis_action_t solis_action_get(size_t index);
/* The chosen one; "Nothing" if it's no longer there. */
solis_action_t solis_action_chosen(void);
void solis_action_run(void);
/* Removes the banner that says what was switched. */
void solis_action_stop(void);
