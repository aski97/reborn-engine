/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's presentation layer: reads the rules' state, never changes it, and
 * draws it or reports it. It draws between the last two states, `alpha` of the
 * way, so motion is smooth at any frame rate. What it keeps of its own are the
 * effects still playing, the balls' trails and the camera's shake, started by
 * the rules' events and timed by the steps, so a replay shows them the same.
 */
#ifndef ORBIT_VIEW_H
#define ORBIT_VIEW_H

#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>
#include <reborn/ui/ui.h>

#include "orbit_rules.h"

/* Plenty for what is ever on screen: when full, a new one replaces the one nearest its end. */
#define ORBIT_MAX_EFFECTS 24u

typedef enum orbit_effect_type {
    ORBIT_EFFECT_NONE,   /* a free slot: a zeroed view has no effects */
    ORBIT_EFFECT_SPARK,  /* a bounce, on the arc or a bumper: a ring growing where it touched */
    ORBIT_EFFECT_TAKE,   /* a pickup taken, or the shield used: a ring in its color */
    ORBIT_EFFECT_BURST,  /* a ball lost: a red ring where it crossed the ring */
    ORBIT_EFFECT_POINTS, /* a star's points, rising */
    ORBIT_EFFECT_COMBO,  /* the new multiplier, rising */
} orbit_effect_type;

typedef struct orbit_effect {
    orbit_effect_type type;
    orbit_pickup_kind kind;  /* TAKE: whose color */
    rb_vec2           point; /* world units */
    u32               value; /* POINTS, COMBO: the number; SPARK: 1 on the arc's middle */
    f32               age;   /* seconds since it started; it ends at its type's duration */
} orbit_effect;

/* Where a ball was at the end of each of its last steps. */
#define ORBIT_TRAIL_POINTS 8u

typedef struct orbit_trail {
    u32     ball; /* its id; 0: no ball, as no ball's is */
    u32     count;
    rb_vec2 points[ORBIT_TRAIL_POINTS]; /* world units, the newest last */
} orbit_trail;

/* Zeroed, it is ready: no effects, no trails, a still camera. */
typedef struct orbit_view {
    orbit_effect effects[ORBIT_MAX_EFFECTS];
    orbit_trail  trails[ORBIT_MAX_BALLS];
    f32          arc_flash; /* seconds left of the arc's flash after a bounce */
    /*
     * The camera's shake: blows add to the trauma (0 to 1), every step drains
     * it; `shake_time`, the steps' seconds, is where its noise is read.
     */
    f32 trauma;
    f32 shake_time;
} orbit_view;

/* What moves, as drawn: the blend of two states. */
typedef struct orbit_pose {
    rb_vec2 balls[ORBIT_MAX_BALLS]; /* as the current state's */
    f32     arc_angle;              /* in (-pi, pi] */
    f32     arc_sweep;
    f32     ring_radius;
} orbit_pose;

/*
 * `alpha` of the way from `previous` to `current`: the balls and the ring along
 * a straight line, the arc along the shorter turn, so crossing +-pi does not
 * swing it round the ring. A ball is matched by its id: one that was not there
 * before is where it is now, not on its way from another's place.
 */
orbit_pose orbit_view_blend(const orbit_state *previous, const orbit_state *current, f32 alpha);

/*
 * Once per step, after orbit_step: the effects age by `dt` and end, the trauma
 * drains, the trails follow the balls (none of it while the game is paused),
 * the step's events start new effects and blows and log a line each: what an
 * agent reads.
 */
void orbit_view_update(orbit_view *view, const orbit_state *state, const orbit_events *events,
                       f32 dt);

/* `camera` shaken by the view's trauma: what to draw through; the mouse aims through `camera`. */
rb_camera2d orbit_view_camera(const orbit_view *view, const rb_camera2d *camera);

/*
 * The field through `camera`: the ring's track, the arc, what is inside the
 * ring, the effects and the balls, what moves blended between `previous` and
 * `current` by `alpha`; the field dark red once the game is over, veiled while
 * paused. Then the HUD in window pixels for a window of `target` pixels: the
 * title's page, the score, the level, the lives, READY, PAUSED, the game over;
 * last the buttons (orbit_input_buttons) as they stand in `ui`. Only inside
 * the game's `render`.
 */
void orbit_view_draw(const orbit_view *view, const orbit_state *previous,
                     const orbit_state *current, f32 alpha, const rb_camera2d *camera,
                     const rb_font *font, rb_vec2 target, const rb_ui *ui, rb_arena *frame,
                     rb_renderer *renderer);

/* A pickup's name, for the log and the commands: "star", "wide"... */
rb_string orbit_pickup_name(orbit_pickup_kind kind);

/*
 * The window icon at `side` pixels: a dark rounded tile with a light border, a
 * faint ring, a blue arc along its top and a yellow ball: the game in
 * miniature. Writes side * side RGBA pixels into `pixels`.
 */
void orbit_view_draw_icon(u32 side, u8 *pixels);

#endif /* ORBIT_VIEW_H */
