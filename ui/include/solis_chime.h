#pragma once

/* The sounds, as 16-bit mono samples worked out as they play, shared by the board
 * and the simulator so both sound the same. Each is two notes, struck and fading,
 * the first ringing on under the second. */

#include <math.h>
#include <stdint.h>

#include "solis_platform.h"

#define SOLIS_CHIME_RATE 22050
#define SOLIS_CHIME_MAX_SAMPLES SOLIS_CHIME_RATE /* no sound is over a second */

typedef struct {
    float notes[2]; /* Hz */
    float gap;      /* seconds from one to the other */
    float length;   /* seconds, in all */
    float attack;   /* seconds to full: longer is softer */
    float decay;    /* how fast it fades */
    float octave;   /* how much of the octave above, for a bell-like tone */
    float level;    /* how loud, 0 to 0.6: more could be too loud for a sample */
} solis_chime_t;

static inline const solis_chime_t *solis_chime(solis_sound_t sound)
{
    static const solis_chime_t chimes[] = {
        /* A5, E6: short and bright. */
        [SOLIS_SOUND_CHIME] = {{880.0f, 1318.5f}, 0.14f, 0.48f, 0.005f, 9.0f, 0.2f, 0.45f},
        /* E5, B5: lower, longer, and about half as loud to the ear (-10 dB):
         * it comes by itself, maybe at night. */
        [SOLIS_SOUND_CHARGING] = {{659.3f, 987.8f}, 0.11f, 0.95f, 0.03f, 5.0f, 0.05f, 0.14f},
    };
    return &chimes[sound];
}

static inline int solis_chime_samples(solis_sound_t sound)
{
    return (int)(solis_chime(sound)->length * SOLIS_CHIME_RATE);
}

static inline int16_t solis_chime_sample(solis_sound_t sound, int i)
{
    const solis_chime_t *c = solis_chime(sound);
    float now = (float)i / SOLIS_CHIME_RATE, out = 0.0f;
    for (int n = 0; n < 2; n++) {
        float t = now - (float)n * c->gap;
        if (t < 0) {
            continue;
        }
        float attack = t < c->attack ? t / c->attack : 1.0f; /* no click */
        float phase = 6.2831853f * c->notes[n] * t;
        out += attack * expf(-t * c->decay) *
               ((1.0f - c->octave) * sinf(phase) +
                c->octave * sinf(2.0f * phase));
    }
    float left = c->length - now; /* the last 50 ms go down to nothing */
    float end = left < 0.05f ? left / 0.05f : 1.0f;
    return (int16_t)(out * end * c->level * 32767.0f);
}
