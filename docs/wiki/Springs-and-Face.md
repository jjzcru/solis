# Springs and the Face App

## Springs

`ui/include/solis_spring.h` is a damped spring: a value that accelerates toward a target and settles, overshooting a little or not at all. Animating with springs instead of fixed durations is what makes motion feel physical: a new target mid-flight bends the motion, and kicking the velocity makes it wobble.

```c
solis_spring_t pupil = solis_spring(0, 14, 0.45f);  /* start, frequency (rad/s), damping */
pupil.target = tilt;                                /* every frame: where it should go */
solis_spring_step(&pupil, dt);                      /* ...and step it */
lv_obj_set_x(obj, (int32_t)(pupil.value * 40));
```

- **Frequency** is how fast it responds: about 6 is slow, 20 snappy, 40 near-instant.
- **Damping** 1 settles without overshoot; below 1 bounces (0.5 lively, 0.3 jelly).
- `solis_spring_step_all` splits a frame into steps of at most 1/240 s and caps a late frame at 0.1 s, so stiff springs stay stable.

The technique comes from studying the price-slider seal on sfgiant.app: a handful of pose parameters, each a spring with its own stiffness (the torso catches up before the limbs), whose targets come from the inputs. That, rather than SVG animation or Lottie, is what makes motion respond naturally to live inputs.

## The Face app

`ui/apps/face/` is the worked example, split so the behaviour can be tested without drawing:

### `face_model.c`: behaviour, in plain C

Each feature is a spring with its own character, and the inputs only set targets:

| Feature | Spring | Driven by |
| --- | --- | --- |
| Where the pupils look | Lively (14, 0.45) | Tilt sets the target (pupils roll downhill); the gyroscope adds to the velocity, flinging them along a turn |
| Dizziness | Slow (3, 1.0) | Spinning faster than 150 °/s; the pupils orbit while dizzy |
| Surprise | (18, 0.6) | A jolt more than 0.7 g from 1 g: wide eyes, small pupils, an "o" mouth |
| Blink | No bounce; closes at 32, opens at 15 | A timer, every 2–5.5 s (sad: slower), sometimes twice. Held shut 0.18 s, including the close. A whole blink is about 370 ms |
| Mood | Slow and smooth (5, 0.9) | Taps cycle happy → neutral → sad; `face_model_set_mood` sets it directly, optionally instantly |
| Wobble | Jelly (16, 0.3) | A tap kicks its velocity |

`face_model_pose()` turns the springs into a pose: pupil position and size, upper and lower lid, lid tilt, mouth curve and width, squash.

### `face.c`: drawing, with plain LVGL shapes

- **Eyes:** each is a transparent container that clips its children, holding the white, the pupil (with a highlight) and the lids. The white must be a **child**, not the container's background: then the white and the lids are drawn in one layer, the lids fully cover the white, and the rounded edge is cut once. With the white as the background, the two anti-aliased edges were drawn separately and left a faint white line around the lids.
- **Lids:** black shapes that slide down and tilt (sad raises the inner corners); a round lower lid rises for smiling eyes.
- **Mouth:** an `lv_line` bent into a parabola.
- **Mood label:** under the mouth, "Happy", "Neutral" or "Sad".
- A 16 ms timer steps the model and redraws. Objects are only touched when their pixels change, so a resting face costs no redraws. The helper doing that, `place()`, also compares the alignment, not just the offsets: a new object's offsets are already (0, 0), so a first request for (0, 0) would otherwise never centre it.
- The timer stops in the background (`pause`) and restarts on `resume`.

### Reading another app's data

Whenever Face comes on screen (`create` and `resume`), it reads Counter's saved count, `counter`/`taps` (see [Storage](Storage.md)): an **odd** count starts it **happy**, an even one (or none saved) **sad**. The mood is set instantly, since the face isn't visible yet; taps then cycle from there.

### Tests

`simulator/test_face.c` covers the model without drawing: springs overshoot and settle, a late frame doesn't explode, the pupils follow tilt and never leave the eye, turns fling them, spinning makes it dizzy and that wears off, a jolt startles it, it blinks at a natural rate, the moods look right, and setting a mood instantly or eased works. See [Testing](Testing.md).

## Other animation tools

- **LVGL animations** (`lv_anim`) on whole objects: move, scale, fade, recolour. Cheap; good for UI motion.
- **Frame sequences** (`lv_animimg`): pixel-art sprites, cheap to play; the plan for the virtual pet.
- **Lottie** (`LV_USE_LOTTIE`, via ThorVG): designer-made vector animation; CPU-heavy on the ESP32-S3, so keep it small. Not enabled.
- **Animated SVG** (`LV_USE_SVG_ANIMATION`): LVGL 9.5 parses SVG's animation tags, but tooling is scarce; not recommended. Not enabled.
