/*
 * Blink's presentation layer (ADR 0014): reads the rules' state, never changes
 * it (`const`), and draws it or reports it. What it keeps of its own are the
 * effects still playing, started by the rules' events and timed by the steps,
 * so a replay shows them the same.
 */
#ifndef BLINK_VIEW_H
#define BLINK_VIEW_H

#include <reborn/camera2d.h>
#include <reborn/font.h>
#include <reborn/renderer.h>

#include "blink_rules.h"

/* More than a step can start: when full, a new effect takes the oldest one's place. */
#define BLINK_MAX_EFFECTS 32u

typedef enum blink_effect_type {
    BLINK_EFFECT_NONE,  /* a free slot: a zeroed view has no effects */
    BLINK_EFFECT_POP,   /* a hit: the target flashes and its outline grows and fades */
    BLINK_EFFECT_MARK,  /* a click outside: a small outline where it landed */
    BLINK_EFFECT_LOST,  /* a square ran out or a trap was clicked: a red flash */
    BLINK_EFFECT_BLAST, /* a bomb or a clear: a ring growing to what it caught */
} blink_effect_type;

typedef struct blink_effect {
    blink_effect_type type;
    rb_rect           area;  /* world units: where it plays; BLAST: the square around its radius */
    blink_kind        kind;  /* POP, BLAST: the target's */
    u32               color; /* POP: the target's */
    f32               age;   /* seconds since it started; it ends at its type's duration */
} blink_effect;

/* Zeroed, it is ready: no effects. */
typedef struct blink_view {
    blink_effect effects[BLINK_MAX_EFFECTS];
} blink_view;

/*
 * Once per step, after blink_step: the effects age by `dt` and end, the
 * step's events start new ones and log a line each, with the score and lives
 * after them: what an agent reads.
 */
void blink_view_update(blink_view *view, const blink_state *state, const blink_events *events,
                       f32 dt);

/*
 * The field, the effects and the targets through `camera`, the field dark red
 * once the game is over; then the HUD in window pixels for a window of
 * `target` pixels: the title (a logo of squares, "PRESS SPACE" blinking), the
 * score, the multiplier, the level and a pip per life while playing, READY
 * before a game's first square, LEVEL N between levels, the final score over
 * the field after the game. Only inside the game's `render`.
 */
void blink_view_draw(const blink_view *view, const blink_state *state, const rb_camera2d *camera,
                     const rb_font *font, rb_vec2 target, rb_renderer *renderer);

/* "chain", "gold"...: for the log and blink.state. */
const char *blink_kind_name(blink_kind kind);

/*
 * The window icon at `side` pixels (ADR 0020): a dark rounded tile with a light
 * border and an orange square in the middle, the game in miniature. Writes
 * side * side RGBA pixels into `pixels`.
 */
void blink_view_draw_icon(u32 side, u8 *pixels);

#endif /* BLINK_VIEW_H */
