#include "face_model.h"

#include <math.h>

/* How far a tilt moves the eyes: about 35 degrees looks all the way. */
#define LOOK_GAIN 1.8f
/* Turning the watch flings the pupils along: per degree per second, as acceleration. */
#define GYRO_FLING 0.14f
/* Spinning faster than this (degrees per second, around the screen) makes it dizzy. */
#define DIZZY_SPIN_DPS 150.0f
/* A jolt: acceleration this far from 1 g. */
#define JOLT_G 0.7f
/* Blinks close quickly and open more slowly, like real eyelids (about a third
 * of a second in all). BLINK_SHUT is how long the lid is held down, counting
 * the time it takes to close. */
#define BLINK_CLOSE_FREQ 32.0f
#define BLINK_OPEN_FREQ 15.0f
#define BLINK_SHUT 0.18f

static float clampf(float x, float lo, float hi)
{
    return x < lo ? lo : x > hi ? hi : x;
}

/* xorshift32: deterministic for a given seed, so tests can rely on it. */
static float random_between(face_model_t *face, float lo, float hi)
{
    uint32_t x = face->random;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    face->random = x;
    return lo + (hi - lo) * (float)(x % 10000) / 10000.0f;
}

void face_model_init(face_model_t *face, uint32_t seed)
{
    *face = (face_model_t){
        /* Lively: overshoots a bit, like googly eyes. */
        .look_x = solis_spring(0, 14, 0.45f),
        .look_y = solis_spring(0, 14, 0.45f),
        /* Eyelids don't bounce; their speed is set per blink (see BLINK_*). */
        .blink = solis_spring(0, BLINK_OPEN_FREQ, 1.0f),
        /* Moods change slowly and smoothly, like the seal's sigh. */
        .mood = solis_spring(1, 5, 0.9f),
        .surprise = solis_spring(0, 18, 0.6f),
        /* Dizziness wears off slowly. */
        .dizzy = solis_spring(0, 3, 1.0f),
        /* Jelly. */
        .squash = solis_spring(0, 16, 0.3f),
        .mood_level = FACE_HAPPY,
        .random = seed ? seed : 1,
    };
    face->next_blink = random_between(face, 1.5f, 4.0f);
}

static const float mood_values[] = {
    [FACE_HAPPY] = 1.0f, [FACE_NEUTRAL] = 0.15f, [FACE_SAD] = -1.0f};

static void update_targets(face_model_t *face, const solis_motion_t *m,
                           float dt)
{
    if (m) {
        /* The pupils roll downhill: opposite to what the accelerometer feels. */
        face->look_x.target = clampf(-m->ax * LOOK_GAIN, -1, 1);
        face->look_y.target = clampf(-m->ay * LOOK_GAIN, -1, 1);
        /* Turning flings them further the same way, then the spring pulls them back. */
        face->look_x.velocity += dt * m->gy * GYRO_FLING;
        face->look_y.velocity -= dt * m->gx * GYRO_FLING;

        face->dizzy.target = fabsf(m->gz) > DIZZY_SPIN_DPS ? 1.0f : 0.0f;
        face->orbit += dt * clampf(m->gz * 0.03f, -12, 12);

        float g = sqrtf(m->ax * m->ax + m->ay * m->ay + m->az * m->az);
        if (fabsf(g - 1.0f) > JOLT_G) {
            face->surprise_hold = 0.9f;
        }
    } else {
        face->look_x.target = face->look_y.target = 0;
        face->dizzy.target = 0;
    }
    /* Keep orbiting for a while after the spinning stops, slowing down. */
    face->orbit += dt * 6.0f * face->dizzy.value;

    face->surprise_hold -= dt;
    face->surprise.target = face->surprise_hold > 0 ? 1.0f : 0.0f;

    face->mood.target = mood_values[face->mood_level];

    /* Blinking: shut briefly every few seconds; not while dizzy or startled. */
    if (face->blink_hold > 0) {
        face->blink_hold -= dt;
        if (face->blink_hold <= 0) {
            face->blink.target = 0.0f;
            face->blink.frequency = BLINK_OPEN_FREQ;
        }
    } else if ((face->next_blink -= dt) <= 0 && face->dizzy.value < 0.3f &&
               face->surprise.value < 0.3f) {
        face->blink_hold = BLINK_SHUT;
        face->blink.target = 1.0f;
        face->blink.frequency = BLINK_CLOSE_FREQ;
        /* Sometimes a double blink. Sad faces blink more slowly. */
        bool twice = random_between(face, 0, 1) < 0.2f;
        float slow = face->mood.value < -0.3f ? 1.6f : 1.0f;
        face->next_blink =
            twice ? 0.3f : slow * random_between(face, 2.0f, 5.5f);
    }
}

void face_model_step(face_model_t *face, const solis_motion_t *motion, float dt)
{
    /* Simulate in short slices so stiff springs and the inputs stay in step. */
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    solis_spring_t *springs[] = {&face->look_x, &face->look_y,   &face->blink,
                                 &face->mood,   &face->surprise, &face->dizzy,
                                 &face->squash};
    while (dt > 0) {
        float slice = dt < 1.0f / 240.0f ? dt : 1.0f / 240.0f;
        update_targets(face, motion, slice);
        solis_spring_step_all(springs,
                              (int)(sizeof springs / sizeof springs[0]), slice);
        dt -= slice;
    }
}

void face_model_poke(face_model_t *face)
{
    face->squash.velocity += 9.0f;
    face->mood_level = (face->mood_level + 1) % 3;
}

void face_model_set_mood(face_model_t *face, face_mood_t mood, bool instant)
{
    face->mood_level = mood;
    face->mood.target = mood_values[mood];
    if (instant) {
        face->mood.value = face->mood.target;
        face->mood.velocity = 0;
    }
}

const char *face_mood_name(face_mood_t mood)
{
    static const char *const names[] = {
        [FACE_HAPPY] = "Happy", [FACE_NEUTRAL] = "Neutral", [FACE_SAD] = "Sad"};
    return names[mood];
}

void face_model_pose(const face_model_t *face, face_pose_t *pose)
{
    float dizzy = clampf(face->dizzy.value, 0, 1);
    float surprise = clampf(face->surprise.value, 0, 1.2f);
    float mood = clampf(face->mood.value, -1.2f, 1.2f);
    float sad = clampf(-mood, 0, 1);
    float happy = clampf(mood, 0, 1);

    /* Dizzy pupils circle; otherwise they look where the springs point. */
    float x =
        face->look_x.value * (1 - dizzy) + 0.75f * dizzy * cosf(face->orbit);
    float y =
        face->look_y.value * (1 - dizzy) + 0.75f * dizzy * sinf(face->orbit);
    float length = sqrtf(x * x + y * y);
    if (length > 1) {
        x /= length;
        y /= length;
    }
    pose->pupil_x = x;
    pose->pupil_y = y;
    pose->pupil_scale = 1.0f - 0.35f * surprise + 0.1f * dizzy;

    /* At rest the lids cover a little of the eye; sadness lowers them,
     * surprise opens them wide, and a blink closes them. */
    float resting = 0.12f + 0.28f * sad + 0.1f * dizzy - 0.12f * surprise;
    pose->upper_lid = clampf(fmaxf(resting, face->blink.value), 0, 1);
    pose->lower_lid = 0.24f * happy * (1 - surprise);
    pose->lid_tilt = sad;

    pose->mouth_curve = mood * (1 - 0.7f * surprise);
    pose->mouth_width = 1.0f - 0.55f * clampf(surprise, 0, 1);
    pose->squash = face->squash.value;
}
