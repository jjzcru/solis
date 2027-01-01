#pragma once

/* The sounds, as 16-bit mono samples worked out from a few numbers, shared by the
 * board and the simulator so both sound the same. Each is two notes, the first
 * ringing on under the second. */

#include <math.h>
#include <stdint.h>

#include "solis_platform.h"

#define SOLIS_CHIME_RATE 22050
#define SOLIS_CHIME_MAX_SAMPLES (SOLIS_CHIME_RATE * 2) /* two seconds */

typedef struct {
    float notes[2]; /* Hz */
    float gap;      /* seconds from one to the other */
    float length;   /* seconds, in all */
    float attack;   /* seconds to full: short is struck, long swells in */
    float decay;    /* how fast it fades */
    float release;  /* seconds at the end to go down to nothing */
    float octave;   /* how much of the octave above, for a bell-like tone */
    float level;    /* how loud, 0 to 0.6: more could be too loud for a sample */
} solis_chime_t;

static inline const solis_chime_t *solis_chime(solis_sound_t sound)
{
    static const solis_chime_t chimes[] = {
        /* A5, E6: short and bright. */
        [SOLIS_SOUND_CHIME] = {{880.0f, 1318.5f}, 0.14f, 0.48f, 0.005f, 9.0f, 0.05f, 0.2f, 0.45f},
        /* E5, B5: one soft sound rather than two notes. The second swells in
         * while the first is still rising, and both fade together. A perfect
         * fifth (3:2), so they don't beat. Quiet: it comes by itself, maybe at
         * night. */
        [SOLIS_SOUND_CHARGING] = {{659.25f, 988.875f}, 0.08f, 1.0f, 0.11f, 3.2f, 0.5f, 0.03f, 0.13f},
    };
    return &chimes[sound];
}

static inline int solis_chime_samples(solis_sound_t sound)
{
    return (int)(solis_chime(sound)->length * SOLIS_CHIME_RATE);
}

/* From asking for it to its end, with the speaker coming on and going off. */
static inline uint32_t solis_chime_ms(solis_sound_t sound)
{
    return (uint32_t)(solis_chime(sound)->length * 1000.0f) + 200;
}

/* 0 to 1, starting and ending level: a change nobody hears as a click. */
static inline float solis_chime_ease(float x)
{
    return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x * x * (3.0f - 2.0f * x);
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
        float attack = solis_chime_ease(t / c->attack);
        /* Within one turn: sinf is many times slower on the board beyond it. */
        float turns = c->notes[n] * t;
        float phase = 6.2831853f * (turns - (float)(int)turns);
        out += attack * expf(-t * c->decay) *
               ((1.0f - c->octave) * sinf(phase) +
                c->octave * sinf(2.0f * phase));
    }
    float end = solis_chime_ease((c->length - now) / c->release);
    return (int16_t)(out * end * c->level * 32767.0f);
}
