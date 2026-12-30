#pragma once

/* Controls for the simulator's stand-ins, for tests. Not part of solis_platform.h. */

#include "solis_platform.h"

/* Makes solis_platform_motion report `motion` instead of following the
 * keyboard. NULL goes back to the keyboard. */
void sim_motion_override(const solis_motion_t *motion);

/* Where solis_store.h keeps its values: loads `path` and saves every change to
 * it. NULL keeps everything in memory (the default, used by tests) and clears it. */
void sim_store_open(const char *path);

/* Sound: how many sounds have played, and the volume they'd play at. The
 * simulator also plays them through the computer's speakers when it has a window. */
int sim_sounds_played(void);
int sim_volume(void);

/* Whether the UI last turned the screen's light on (solis_platform_set_screen_on). */
bool sim_screen_on(void);

/* Wi-Fi: false is every router being off. A connection is lost and its rejoin
 * fails, and so do new joins, until it's true again. */
void sim_wifi_routers(bool on);

/* The setup page without a socket: runs one request through the same routes
 * the simulator's server at http://localhost:8080 uses, and returns the reply's
 * status; `body` (may be NULL) gets the reply's body. */
#include "solis_portal.h"
int sim_portal_request(const char *method, const char *path,
                       const char *request_body, char *body, size_t size);
