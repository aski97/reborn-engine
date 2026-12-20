/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Blink's presentation layer: reads the rules' state, never changes it, and
 * draws it or reports it. What it keeps of its own are the effects still
 * playing and the camera's shake, started by the rules' events and timed by the
 * steps, so a replay shows them the same.
 */
#ifndef BLINK_VIEW_H
#define BLINK_VIEW_H

#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>
#include <reborn/ui/ui.h>

#include "blink_rules.h"

/*
 * More than one click starts, a clear's included; when full, a new effect takes
 * the place of the one nearest its end.
 */
#define BLINK_MAX_EFFECTS 64u

typedef enum blink_effect_type {
    BLINK_EFFECT_NONE,  /* a free slot: a zeroed view has no effects */
    BLINK_EFFECT_POP,   /* a hit: the target flashes and its outline grows and fades */
    BLINK_EFFECT_MARK,  /* a click outside: a small outline where it landed */
    BLINK_EFFECT_LOST,  /* a square ran out or a trap was clicked: a red flash */
    BLINK_EFFECT_BLAST, /* a bomb or a clear: a ring growing to what it caught */
    BLINK_EFFECT_SCORE, /* a hit's points: "+3" rising from the target and fading */
    BLINK_EFFECT_COMBO, /* the multiplier raised: "x2" rising above the target, larger */
} blink_effect_type;

typedef struct blink_effect {
    blink_effect_type type;
    rb_rect           area;  /* world units: where it plays; BLAST: the square around its radius */
    blink_kind        kind;  /* POP, BLAST: the target's */
    u32               color; /* POP, SCORE: the target's */
    u32               value; /* SCORE: the points; COMBO: the multiplier */
    f32               age;   /* seconds since it started; it ends at its type's duration */
} blink_effect;

/* Zeroed, it is ready: no effects, a still camera. */
typedef struct blink_view {
    blink_effect effects[BLINK_MAX_EFFECTS];
    /*
     * The camera's shake: blows add to the trauma (0 to 1), every step drains
     * it; `shake_time`, the steps' seconds, is where its noise is read.
     */
    f32 trauma;
    f32 shake_time;
} blink_view;

/*
 * Once per step, after blink_step: the effects age by `dt` and end, the
 * trauma drains (neither while paused), the step's events start new effects
 * and blows (a bomb, a clear, a life lost) and log a line each, with the score
 * and lives after them: what an agent reads.
 */
void blink_view_update(blink_view *view, const blink_state *state, const blink_events *events,
                       f32 dt);

/*
 * The field, the effects and the targets through `camera`, the field dark red
 * once the game is over, empty while paused; then the HUD in window pixels
 * for a window of `target` pixels: the title's page (the menu, the shop, the
 * legend, the credits), the score, the multiplier, the level and a pip per life
 * while playing, the points and the multiplier rising from the targets hit,
 * READY before a game's first square and after a resume, LEVEL N between
 * levels, PAUSED, the final score over the field after the game; last, the
 * buttons (blink_input_buttons) as they stand in `ui`. Its texts are
 * composed in `frame`, the frame arena. Only inside the game's `render`.
 */
void blink_view_draw(const blink_view *view, const blink_state *state, const rb_camera2d *camera,
                     const rb_font *font, rb_vec2 target, const rb_ui *ui, rb_arena *frame,
                     rb_renderer *renderer);

/*
 * `camera` shaken by the view's trauma: what to draw through, and what turns
 * a click into a world point, so a click hits what the player saw.
 */
rb_camera2d blink_view_camera(const blink_view *view, const rb_camera2d *camera);

/* "chain", "gold"...: for the log and blink.state. */
rb_string blink_kind_name(blink_kind kind);

/*
 * The window icon at `side` pixels: a dark rounded tile with a light border and
 * an orange square in the middle, the game in miniature. Writes side * side
 * RGBA pixels into `pixels`.
 */
void blink_view_draw_icon(u32 side, u8 *pixels);

#endif /* BLINK_VIEW_H */
