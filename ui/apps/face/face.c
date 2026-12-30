/* A face whose eyes follow the motion sensor: tilt and the pupils roll downhill,
 * turn and they're flung along, spin and it gets dizzy, knock it and it's
 * startled, tap and it wobbles and changes mood. The behaviour is in
 * face_model.c; this file only draws it, with plain LVGL shapes. */
#include <math.h>

#include "face_model.h"
#include "solis_app.h"
#include "solis_platform.h"
#include "solis_store.h"
#include "solis_ui.h"

#define FRAME_MS 16

#define EYE_W 120
#define EYE_H 150
#define EYE_GAP 36  /* between the eyes */
#define EYE_Y (-35) /* eye centres, from the screen centre */
#define PUPIL 58
#define HIGHLIGHT 16
#define LOWER_LID 170 /* diameter of the circle that forms the lower lid */
#define LID_TILT_DEG 16
#define MOUTH_Y 95
#define MOUTH_W 110
#define MOUTH_DEPTH 28
#define MOUTH_POINTS 11

#define EYE_COLOR 0xF5F5F5
#define PUPIL_COLOR 0x141414
#define FACE_COLOR 0x000000 /* the lids are cut from the background */

/* Each eye is a transparent, clipping container holding the white, the pupil
 * and the lids. The white must be a child, not the container's own background:
 * then the white and the lids are drawn together in one layer, the lids cover
 * the white fully, and the rounded edge is cut once. With the white as the
 * container's background, its anti-aliased edge and the clipped lids' edge were
 * drawn separately and left a faint white line around the lids. */
typedef struct {
    lv_obj_t *eye;    /* transparent: only clips its children */
    lv_obj_t *sclera; /* the white */
    lv_obj_t *pupil, *upper_lid, *lower_lid;
    int side; /* -1 left, +1 right */
} eye_t;

static face_model_t model;
static eye_t eyes[2];
static lv_obj_t *mouth;
static lv_point_precise_t mouth_points[MOUTH_POINTS];
static lv_timer_t *timer;
static uint32_t last_tick;
static lv_obj_t *mood_label;

/* The face starts in a mood set by another app's saved value: Counter's count
 * ("counter"/"taps"). Odd starts happy; even, including zero or never counted,
 * starts sad. Applied each time the face comes on screen, instantly, since it
 * isn't visible yet. */
static void start_mood_from_counter(void)
{
    int32_t taps = 0;
    solis_store_get_i32("counter", "taps", &taps);
    face_model_set_mood(&model, taps % 2 != 0 ? FACE_HAPPY : FACE_SAD, true);
}

static void show_mood(void)
{
    lv_label_set_text(mood_label, face_mood_name(model.mood_level));
}

/* ---- drawing ---- */

static lv_obj_t *shape(lv_obj_t *parent, int32_t w, int32_t h, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static void create_eye(eye_t *eye, lv_obj_t *screen, int side)
{
    eye->side = side;
    eye->eye = shape(screen, EYE_W, EYE_H, FACE_COLOR);
    lv_obj_set_style_bg_opa(eye->eye, LV_OPA_TRANSP, 0);
    lv_obj_set_style_clip_corner(eye->eye, true,
                                 0); /* lids and pupil stay inside the eye */
    eye->sclera = shape(eye->eye, EYE_W, EYE_H, EYE_COLOR);

    eye->pupil = shape(eye->eye, PUPIL, PUPIL, PUPIL_COLOR);
    lv_obj_t *highlight = shape(eye->pupil, HIGHLIGHT, HIGHLIGHT, EYE_COLOR);
    lv_obj_align(highlight, LV_ALIGN_CENTER, -PUPIL / 5, -PUPIL / 5);

    /* Lids are wider than the eye so they still cover it when tilted. */
    eye->upper_lid = shape(eye->eye, EYE_W * 2, EYE_H, FACE_COLOR);
    lv_obj_set_style_radius(eye->upper_lid, 0, 0);
    /* A circle, so its top edge curves like a cheek pushing up. */
    eye->lower_lid = shape(eye->eye, LOWER_LID, LOWER_LID, FACE_COLOR);
}

/* Moves or resizes only when the pixels change, so a still face costs no redraws.
 * The alignment is compared too: a new object's offsets are already 0, so a
 * first request for (0, 0) would otherwise never set the alignment, leaving the
 * object in the top-left corner. */
static void place(lv_obj_t *obj, lv_align_t align, int32_t x, int32_t y)
{
    if (lv_obj_get_style_align(obj, LV_PART_MAIN) != align ||
        lv_obj_get_x_aligned(obj) != x || lv_obj_get_y_aligned(obj) != y) {
        lv_obj_align(obj, align, x, y);
    }
}

static void resize(lv_obj_t *obj, int32_t w, int32_t h)
{
    if (lv_obj_get_width(obj) != w || lv_obj_get_height(obj) != h) {
        lv_obj_set_size(obj, w, h);
    }
}

static void draw_eye(eye_t *e, const face_pose_t *p)
{
    /* Squashed: wider and shorter. */
    int32_t w = (int32_t)lroundf(EYE_W * (1 + 0.12f * p->squash));
    int32_t h = (int32_t)lroundf(EYE_H * (1 - 0.2f * p->squash));
    resize(e->eye, w, h);
    place(e->eye, LV_ALIGN_CENTER, e->side * (EYE_W + EYE_GAP) / 2, EYE_Y);
    resize(e->sclera, w, h);
    place(e->sclera, LV_ALIGN_CENTER, 0, 0);

    int32_t pupil = (int32_t)lroundf(PUPIL * p->pupil_scale);
    resize(e->pupil, pupil, pupil);
    float reach_x = (w - pupil) / 2.0f - 6, reach_y = (h - pupil) / 2.0f - 6;
    place(e->pupil, LV_ALIGN_CENTER, (int32_t)lroundf(p->pupil_x * reach_x),
          (int32_t)lroundf(p->pupil_y * reach_y));

    /* The upper lid's bottom edge comes down to upper_lid of the eye's height,
     * pivoting on the middle of that edge. Sad: the inner corner rises. */
    int32_t lid_bottom = (int32_t)lroundf(p->upper_lid * h);
    resize(e->upper_lid, EYE_W * 2, h);
    place(e->upper_lid, LV_ALIGN_TOP_MID, 0, lid_bottom - h);
    lv_obj_set_style_transform_pivot_x(e->upper_lid, EYE_W, 0);
    lv_obj_set_style_transform_pivot_y(e->upper_lid, h, 0);
    /* LVGL rotates clockwise for positive angles: the left eye's lid turns
     * clockwise and the right eye's counterclockwise, raising the inner corners. */
    int32_t tilt = (int32_t)lroundf(e->side * p->lid_tilt * LID_TILT_DEG * 10);
    if (lv_obj_get_style_transform_rotation(e->upper_lid, 0) != tilt) {
        lv_obj_set_style_transform_rotation(e->upper_lid, tilt, 0);
    }

    /* Happy: a round lower lid rises, giving smiling eyes. */
    place(e->lower_lid, LV_ALIGN_TOP_MID, 0,
          h - (int32_t)lroundf(p->lower_lid * h));
}

static void draw_mouth(const face_pose_t *p)
{
    float half = MOUTH_W * p->mouth_width / 2;
    float lift = p->mouth_curve * MOUTH_DEPTH;
    bool changed = false;
    for (int i = 0; i < MOUTH_POINTS; i++) {
        float t =
            -1 + 2.0f * i / (MOUTH_POINTS - 1); /* -1..1 across the mouth */
        lv_value_precise_t x =
            (lv_value_precise_t)lroundf(MOUTH_W / 2 + 10 + t * half);
        /* A parabola: a smile lifts the corners, a frown drops them. */
        lv_value_precise_t y = (lv_value_precise_t)lroundf(
            MOUTH_DEPTH + 8 - lift * t * t + lift / 2);
        changed |= mouth_points[i].x != x || mouth_points[i].y != y;
        mouth_points[i] = (lv_point_precise_t){x, y};
    }
    if (changed) {
        lv_line_set_points_mutable(mouth, mouth_points, MOUTH_POINTS);
    }
}

static void draw(void)
{
    face_pose_t pose;
    face_model_pose(&model, &pose);
    draw_eye(&eyes[0], &pose);
    draw_eye(&eyes[1], &pose);
    draw_mouth(&pose);
}

/* ---- running it ---- */

static void tick(lv_timer_t *t)
{
    (void)t;
    float dt = lv_tick_elaps(last_tick) / 1000.0f;
    last_tick = lv_tick_get();

    solis_motion_t motion;
    bool has_motion = solis_platform_motion(&motion);
    face_model_step(&model, has_motion ? &motion : NULL, dt);
    draw();
}

static void start_timer(void)
{
    last_tick = lv_tick_get();
    timer = lv_timer_create(tick, FRAME_MS, NULL);
}

static void stop_timer(void)
{
    if (timer) {
        lv_timer_delete(timer);
        timer = NULL;
    }
}

static void set_opa(void *obj, int32_t opa)
{
    lv_obj_set_style_opa(obj, (lv_opa_t)opa, 0);
}

static void on_tap(lv_event_t *e)
{
    (void)e;
    face_model_poke(&model); /* the next mood */
    show_mood();
}

static void create(lv_obj_t *screen)
{
    face_model_init(&model, lv_tick_get() | 1);
    start_mood_from_counter();
    lv_obj_add_flag(screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(screen, on_tap, LV_EVENT_CLICKED, NULL);

    create_eye(&eyes[0], screen, -1);
    create_eye(&eyes[1], screen, +1);

    mouth = lv_line_create(screen);
    lv_obj_set_size(mouth, MOUTH_W + 20, 2 * MOUTH_DEPTH + 16);
    lv_obj_align(mouth, LV_ALIGN_CENTER, 0, MOUTH_Y);
    lv_obj_set_style_line_width(mouth, 10, 0);
    lv_obj_set_style_line_rounded(mouth, true, 0);
    lv_obj_set_style_line_color(mouth, lv_color_hex(EYE_COLOR), 0);
    lv_obj_remove_flag(mouth, LV_OBJ_FLAG_CLICKABLE);

    /* A hint that fades away. */
    lv_obj_t *hint = lv_label_create(screen);
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x8E8E93), 0);
    lv_label_set_text(hint, "Tilt me, spin me, tap me");
    lv_obj_align(hint, LV_ALIGN_CENTER, 0, 180);

    mood_label = lv_label_create(screen);
    lv_obj_set_style_text_font(mood_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(mood_label, lv_color_hex(0x8E8E93), 0);
    lv_obj_align(mood_label, LV_ALIGN_CENTER, 0, 152);
    show_mood();
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, hint);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_delay(&a, 3000);
    lv_anim_set_duration(&a, 800);
    lv_anim_set_exec_cb(&a, set_opa);
    lv_anim_start(&a);

    draw();
    start_timer();
}

/* Also reached when the app is closed from recents, already paused. */
static void destroy(void)
{
    stop_timer();
    mood_label = NULL; /* deleted with the screen */
}

/* In the background, stop reading the sensor and redrawing. */
static void pause_app(void)
{
    stop_timer();
}

/* Coming back: Counter may have changed its count meanwhile. */
static void resume_app(void)
{
    start_mood_from_counter();
    show_mood();
    draw();
    start_timer();
}

const solis_app_t face_app = {
    .id = "face",
    .name = "Face",
    .icon = SOLIS_ICON_SMILEY,
    .color = 0xFF9F0A,
    .create = create,
    .destroy = destroy,
    .pause = pause_app,
    .resume = resume_app,
};
