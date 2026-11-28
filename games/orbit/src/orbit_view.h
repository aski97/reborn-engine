/*
 * Orbit's presentation layer (ADR 0014): reads the rules' state, never changes
 * it (`const`), and draws it or reports it. It draws between the last two
 * states (ADR 0030), `alpha` of the way, so motion is smooth at any frame
 * rate. What it keeps of its own are the effects still playing, started by
 * the rules' events and timed by the steps, so a replay shows them the same.
 */
#ifndef ORBIT_VIEW_H
#define ORBIT_VIEW_H

#include <reborn/camera2d.h>
#include <reborn/font.h>
#include <reborn/renderer.h>

#include "orbit_rules.h"

/* More than a step can start: when full, a new one replaces the one nearest its end. */
#define ORBIT_MAX_EFFECTS 16u

typedef enum orbit_effect_type {
    ORBIT_EFFECT_NONE,  /* a free slot: a zeroed view has no effects */
    ORBIT_EFFECT_SPARK, /* a bounce: a ring growing and fading where the ball touched the arc */
    ORBIT_EFFECT_BURST, /* a miss: a red ring where the ball crossed the ring */
} orbit_effect_type;

typedef struct orbit_effect {
    orbit_effect_type type;
    rb_vec2           point; /* world units: where the ball touched the ring */
    f32               age;   /* seconds since it started; it ends at its type's duration */
} orbit_effect;

/* Zeroed, it is ready: no effects. */
typedef struct orbit_view {
    orbit_effect effects[ORBIT_MAX_EFFECTS];
    f32          arc_flash; /* seconds left of the arc's flash after a bounce */
} orbit_view;

/* What moves, as drawn: the blend of two states. */
typedef struct orbit_pose {
    rb_vec2 ball;
    f32     arc_angle; /* in (-pi, pi] */
    f32     ring_radius;
} orbit_pose;

/*
 * `alpha` of the way from `previous` to `current` (ADR 0011): the ball and the
 * ring along a straight line, the arc along the shorter turn, so crossing
 * +-pi does not swing it round the ring.
 */
orbit_pose orbit_view_blend(const orbit_state *previous, const orbit_state *current, f32 alpha);

/*
 * Once per step, after orbit_step: the effects age by `dt` and end (not while
 * the game is paused), the step's events start new ones and log a line each,
 * with the score and lives after them: what an agent reads.
 */
void orbit_view_update(orbit_view *view, const orbit_state *state, const orbit_events *events,
                       f32 dt);

/*
 * The HUD's scale (ADR 0021, G1), as Blink computes it: how many window
 * pixels one pixel of the builtin font covers, a whole number so the text
 * stays sharp. One per 180 pixels of window height, at least 1.
 */
f32 orbit_view_hud_scale(f32 pixel_height);

/*
 * The field through `camera`: the ring's track, the arc, the effects and the
 * ball, blended between `previous` and `current` by `alpha`; the field dark
 * red once the game is over, veiled while paused. Then the HUD in window
 * pixels for a window of `target` pixels: the title, the score and a pip per
 * life, READY, PAUSED, the game over. Only inside the game's `render`.
 */
void orbit_view_draw(const orbit_view *view, const orbit_state *previous,
                     const orbit_state *current, f32 alpha, const rb_camera2d *camera,
                     const rb_font *font, rb_vec2 target, rb_renderer *renderer);

/*
 * The window icon at `side` pixels (ADR 0020): a dark rounded tile with a
 * light border, a faint ring, a blue arc along its top and a yellow ball: the
 * game in miniature. Writes side * side RGBA pixels into `pixels`.
 */
void orbit_view_draw_icon(u32 side, u8 *pixels);

#endif /* ORBIT_VIEW_H */
