#pragma once

/* Controls for the simulator's stand-ins, for tests. Not part of solis_platform.h. */

#include "solis_platform.h"

/* Makes solis_platform_motion report `motion` instead of following the
 * keyboard. NULL goes back to the keyboard. */
void sim_motion_override(const solis_motion_t *motion);
