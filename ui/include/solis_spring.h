#pragma once

/*
 * A damped spring: a value that accelerates toward a target and settles,
 * overshooting a little or not at all. Animating with springs instead of fixed
 * durations is what makes motion feel physical: a new target mid-flight just
 * bends the motion, and giving the velocity a kick makes it wobble.
 *
 *   frequency  how fast it responds, in radians per second (~6 slow, ~20 snappy, ~40 instant)
 *   damping    1 settles without overshoot; below 1 bounces (0.5 is lively, 0.3 is jelly)
 *
 * Step with small time steps (solis_spring_step_all splits long frames) so
 * stiff springs stay stable even when a frame is late.
 */

#include <math.h>
#include <stdbool.h>

typedef struct {
    float value;
    float velocity;
    float target;
    float frequency;
    float damping;
} solis_spring_t;

static inline solis_spring_t solis_spring(float value, float frequency,
                                          float damping)
{
    return (solis_spring_t){.value = value,
                            .target = value,
                            .frequency = frequency,
                            .damping = damping};
}

static inline void solis_spring_step(solis_spring_t *s, float dt)
{
    float w = s->frequency;
    s->velocity += dt * (w * w * (s->target - s->value) -
                         2.0f * s->damping * w * s->velocity);
    s->value += dt * s->velocity;
}

/* Steps every spring by `dt` seconds, in steps of at most 1/240 s. Long gaps
 * (a frame that came very late, or the app coming back from the background)
 * are capped at 0.1 s, so nothing jumps. */
static inline void solis_spring_step_all(solis_spring_t *springs[], int count,
                                         float dt)
{
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    while (dt > 0.0f) {
        float step = dt < 1.0f / 240.0f ? dt : 1.0f / 240.0f;
        for (int i = 0; i < count; i++) {
            solis_spring_step(springs[i], step);
        }
        dt -= step;
    }
}

/* True once the spring has settled on its target. */
static inline bool solis_spring_at_rest(const solis_spring_t *s)
{
    return fabsf(s->target - s->value) < 0.001f && fabsf(s->velocity) < 0.01f;
}
