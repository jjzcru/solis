#pragma once

/*
 * The face's behaviour, separate from how it's drawn: plain C, no LVGL, so it
 * can be tested on its own. Each feature is a spring (see solis_spring.h) whose
 * target comes from the inputs; face.c turns the resulting pose into shapes.
 */

#include <stdint.h>

#include "solis_platform.h"
#include "solis_spring.h"

typedef enum { FACE_HAPPY, FACE_NEUTRAL, FACE_SAD } face_mood_t;

typedef struct {
    solis_spring_t look_x, look_y; /* where the pupils point, -1..1 */
    solis_spring_t blink;          /* 0 open, 1 closed */
    solis_spring_t mood;           /* -1 sad .. +1 happy */
    solis_spring_t surprise;       /* 0..1, after a jolt */
    solis_spring_t dizzy;          /* 0..1, while and after spinning */
    solis_spring_t squash;         /* wobble after a poke, around 0 */

    face_mood_t mood_level;
    float next_blink;    /* seconds until the next blink */
    float blink_hold;    /* seconds the current blink stays shut */
    float surprise_hold; /* seconds the surprise lasts */
    float orbit;         /* angle of the dizzy pupils, radians */
    uint32_t random;
} face_model_t;

/* The shapes to draw, all in unitless amounts; face.c decides pixels. */
typedef struct {
    float pupil_x, pupil_y; /* -1..1 within the eye, inside the unit circle */
    float pupil_scale;      /* 1 normal; smaller when surprised */
    float upper_lid;        /* 0 open .. 1 closed */
    float lower_lid;        /* 0 .. ~0.3: cheeks pushing up when happy */
    float lid_tilt;         /* 0 .. 1: inner corners raised, when sad */
    float mouth_curve;      /* -1 frown .. +1 smile */
    float mouth_width;      /* 1 normal; narrower, an "o", when surprised */
    float squash;           /* 0 at rest; positive is squashed flat */
} face_pose_t;

void face_model_init(face_model_t *face, uint32_t seed);

/* Advances by `dt` seconds. `motion` is NULL when there's no sensor. */
void face_model_step(face_model_t *face, const solis_motion_t *motion,
                     float dt);

/* A tap: a squashy wobble, and the next mood (happy, neutral, sad, happy...). */
void face_model_poke(face_model_t *face);

/* Sets the mood. `instant` jumps straight to it (for a face not on screen yet);
 * otherwise it eases in like any other mood change. */
void face_model_set_mood(face_model_t *face, face_mood_t mood, bool instant);

/* "Happy", "Neutral" or "Sad". */
const char *face_mood_name(face_mood_t mood);

void face_model_pose(const face_model_t *face, face_pose_t *pose);
