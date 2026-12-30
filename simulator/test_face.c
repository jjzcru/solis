/* The face's behaviour (ui/apps/face/face_model.c), without drawing anything. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../ui/apps/face/face_model.h"
#include "solis_spring.h"

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "line %d: %s\n", __LINE__, #condition);            \
            return 1;                                                          \
        }                                                                      \
    } while (0)

static const solis_motion_t level = {.az = 1};

/* Lying flat, tilted by `degrees`: right edge down (x) and bottom edge down (y). */
static solis_motion_t tilted(float right_deg, float down_deg)
{
    float r = right_deg * 3.14159265f / 180, d = down_deg * 3.14159265f / 180;
    return (solis_motion_t){
        .ax = -sinf(r), .ay = -sinf(d), .az = cosf(r) * cosf(d)};
}

static face_pose_t run(face_model_t *face, const solis_motion_t *motion,
                       float seconds)
{
    for (float t = 0; t < seconds; t += 1.0f / 60) {
        face_model_step(face, motion, 1.0f / 60);
    }
    face_pose_t pose;
    face_model_pose(face, &pose);
    return pose;
}

static int test_springs(void)
{
    solis_spring_t s = solis_spring(0, 14, 0.45f);
    s.target = 1;
    float peak = 0;
    for (int i = 0; i < 240 * 2; i++) {
        solis_spring_step(&s, 1.0f / 240);
        peak = fmaxf(peak, s.value);
    }
    CHECK(peak > 1.05f);             /* an underdamped spring overshoots... */
    CHECK(solis_spring_at_rest(&s)); /* ...and settles */

    /* A late frame doesn't blow up a stiff spring. */
    solis_spring_t stiff = solis_spring(0, 45, 1);
    stiff.target = 1;
    solis_spring_t *springs[] = {&stiff};
    solis_spring_step_all(springs, 1, 5.0f);
    CHECK(isfinite(stiff.value) && stiff.value > 0.9f && stiff.value < 1.1f);
    return 0;
}

static int test_eyes_follow_tilt(void)
{
    face_model_t face;
    face_model_init(&face, 7);

    face_pose_t pose = run(&face, &level, 1.5f);
    CHECK(fabsf(pose.pupil_x) < 0.05f && fabsf(pose.pupil_y) < 0.05f);

    solis_motion_t right = tilted(30, 0);
    pose = run(&face, &right, 1.5f);
    CHECK(pose.pupil_x > 0.6f); /* rolled downhill, to the right */
    CHECK(fabsf(pose.pupil_y) < 0.1f);

    solis_motion_t toward_you = tilted(0, 30);
    pose = run(&face, &toward_you, 1.5f);
    CHECK(pose.pupil_y > 0.6f && fabsf(pose.pupil_x) < 0.1f);

    /* Without a sensor the eyes return to the middle. */
    pose = run(&face, NULL, 1.5f);
    CHECK(fabsf(pose.pupil_x) < 0.05f && fabsf(pose.pupil_y) < 0.05f);

    /* Pupils never leave the eye, however steep. */
    solis_motion_t corner = tilted(80, 80);
    for (int i = 0; i < 120; i++) {
        pose = run(&face, &corner, 1.0f / 60);
        CHECK(pose.pupil_x * pose.pupil_x + pose.pupil_y * pose.pupil_y <=
              1.0001f);
    }
    return 0;
}

static int test_gyro_flings(void)
{
    face_model_t still, turned;
    face_model_init(&still, 7);
    face_model_init(&turned, 7);
    run(&still, &level, 1);
    run(&turned, &level, 1);

    /* Same tilt, but one arrives turning fast: its pupils get flung further. */
    solis_motion_t right = tilted(20, 0);
    solis_motion_t right_turning = right;
    right_turning.gy = 300;
    face_pose_t a = run(&still, &right, 0.15f);
    face_pose_t b = run(&turned, &right_turning, 0.15f);
    CHECK(b.pupil_x > a.pupil_x + 0.1f);
    return 0;
}

static int test_spin_makes_dizzy(void)
{
    face_model_t face;
    face_model_init(&face, 7);
    solis_motion_t spinning = level;
    spinning.gz = 400;
    run(&face, &spinning, 2);
    CHECK(face.dizzy.value > 0.8f);

    /* Dizzy pupils go round: sample a few points of the orbit. */
    float min_x = 1, max_x = -1;
    for (int i = 0; i < 60; i++) {
        face_pose_t pose = run(&face, &spinning, 1.0f / 60);
        min_x = fminf(min_x, pose.pupil_x);
        max_x = fmaxf(max_x, pose.pupil_x);
    }
    CHECK(max_x - min_x > 0.8f);

    run(&face, &level, 4);
    CHECK(face.dizzy.value < 0.1f); /* it wears off */
    return 0;
}

static int test_jolt_surprises(void)
{
    face_model_t face;
    face_model_init(&face, 7);
    face_pose_t calm = run(&face, &level, 1);

    solis_motion_t knock = level;
    knock.ax = 2.5f;
    face_model_step(&face, &knock, 1.0f / 60);
    face_pose_t startled = run(&face, &level, 0.3f);
    CHECK(startled.pupil_scale < calm.pupil_scale - 0.2f); /* pupils shrink */
    CHECK(startled.upper_lid < calm.upper_lid);            /* eyes open wide */
    CHECK(startled.mouth_width < 0.7f);                    /* "o" */

    face_pose_t later = run(&face, &level, 2);
    CHECK(fabsf(later.pupil_scale - calm.pupil_scale) < 0.05f);
    return 0;
}

static int test_blinks(void)
{
    face_model_t face;
    face_model_init(&face, 7);
    int closed = 0;
    bool was_closed = false;
    for (int i = 0; i < 60 * 12; i++) {
        face_pose_t pose = run(&face, &level, 1.0f / 60);
        bool shut = pose.upper_lid > 0.9f;
        closed += shut && !was_closed;
        was_closed = shut;
    }
    CHECK(closed >= 2 && closed <= 10); /* every few seconds */
    CHECK(!was_closed || closed > 0);
    return 0;
}

static int test_moods(void)
{
    face_model_t face;
    face_model_init(&face, 7);
    face_pose_t happy = run(&face, &level, 2);
    CHECK(happy.mouth_curve > 0.8f && happy.lower_lid > 0.2f &&
          happy.lid_tilt < 0.05f);

    face_model_poke(&face); /* neutral */
    face_model_step(&face, &level, 0.05f);
    CHECK(face.squash.value > 0.1f); /* the poke squashes it */
    face_model_poke(&face);          /* sad */
    face_pose_t sad = run(&face, &level, 2);
    CHECK(sad.mouth_curve < -0.8f);
    CHECK(sad.lid_tilt > 0.9f);
    CHECK(sad.upper_lid > happy.upper_lid + 0.2f || sad.upper_lid > 0.9f);
    CHECK(fabsf(sad.squash) < 0.05f); /* the wobble has settled */

    face_model_poke(&face); /* back to happy */
    face_pose_t again = run(&face, &level, 2);
    CHECK(again.mouth_curve > 0.8f);
    return 0;
}

static int test_set_mood(void)
{
    face_model_t face;
    face_model_init(&face, 7);
    run(&face, &level, 2);

    /* Instantly: the very next pose is fully sad, with no easing. */
    face_model_set_mood(&face, FACE_SAD, true);
    face_pose_t pose;
    face_model_pose(&face, &pose);
    CHECK(face.mood_level == FACE_SAD && pose.mouth_curve < -0.95f);

    /* Otherwise it eases in. */
    face_model_set_mood(&face, FACE_HAPPY, false);
    pose = run(&face, &level, 0.1f);
    CHECK(pose.mouth_curve < 0.5f);
    pose = run(&face, &level, 2);
    CHECK(pose.mouth_curve > 0.9f);

    CHECK(strcmp(face_mood_name(FACE_HAPPY), "Happy") == 0);
    CHECK(strcmp(face_mood_name(FACE_NEUTRAL), "Neutral") == 0);
    CHECK(strcmp(face_mood_name(FACE_SAD), "Sad") == 0);
    return 0;
}

int main(void)
{
    int (*tests[])(void) = {test_springs,        test_eyes_follow_tilt,
                            test_gyro_flings,    test_spin_makes_dizzy,
                            test_jolt_surprises, test_blinks,
                            test_moods,          test_set_mood};
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
        if (tests[i]()) {
            fprintf(stderr, "face test %zu failed\n", i + 1);
            return 1;
        }
    }
    puts("ok");
    return 0;
}
