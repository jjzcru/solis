#pragma once

/* The chime, as 16-bit mono samples, shared by the board and the simulator so
 * both sound the same: two rising notes (A5, E6), each struck and fading. */

#include <math.h>
#include <stdint.h>

#define SOLIS_CHIME_RATE 22050
#define SOLIS_CHIME_NOTE_SAMPLES (SOLIS_CHIME_RATE * 14 / 100) /* 140 ms */
#define SOLIS_CHIME_SAMPLES                                                    \
    (SOLIS_CHIME_NOTE_SAMPLES * 2 +                                            \
     SOLIS_CHIME_RATE / 5) /* and a 200 ms tail */

static inline int16_t solis_chime_sample(int i)
{
    static const float notes[] = {880.0f, 1318.5f};
    float out = 0.0f;
    for (int n = 0; n < 2; n++) {
        int t =
            i -
            n * SOLIS_CHIME_NOTE_SAMPLES; /* each note rings on under the next */
        if (t < 0) {
            continue;
        }
        float seconds = (float)t / SOLIS_CHIME_RATE;
        float attack = t < 110 ? (float)t / 110.0f : 1.0f; /* 5 ms, no click */
        float decay = expf(-seconds * 9.0f);
        /* A little of the octave above, for a bell-like tone. */
        float phase = 6.2831853f * notes[n] * seconds;
        out +=
            attack * decay * (0.8f * sinf(phase) + 0.2f * sinf(2.0f * phase));
    }
    return (int16_t)(out * 0.45f * 32767.0f);
}
