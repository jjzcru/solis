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
 * simulator also plays them through the Mac's speakers when it has a window. */
int sim_sounds_played(void);
int sim_volume(void);
