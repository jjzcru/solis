#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * What the simulator needs from the computer it runs on. platform.c and the
 * tests use only this and POSIX, so they build anywhere:
 *
 *   host_sdl.c        a window's keyboard and the speakers, through SDL
 *   host_headless.c   neither: for the tests, on a Mac or on Linux
 *
 * The window itself is main.c, which is only built along with host_sdl.c.
 */

/* The keys that move the pretend watch (see platform.c), true while held. */
typedef struct {
    bool left, right, up, down; /* arrows: tilt */
    bool spin_left, spin_right; /* Q, E */
    bool jolt;                  /* space */
    bool arm_down;              /* R */
    bool cable;                 /* C: plugs the charger in and out */
} sim_keys_t;

/* All false when there's no keyboard. */
sim_keys_t sim_host_keys(void);

/* Whether there are speakers to play on; without them, sounds are only counted. */
bool sim_host_has_speakers(void);

/* Plays mono 16-bit samples at `rate` Hz, in place of what's still playing. */
void sim_host_play(const int16_t *samples, size_t count, int rate);
