/* Blink's presentation layer (ADR 0014). */
#include "blink_view.h"

#include <math.h>
#include <stdio.h>

#include <reborn/assert.h>
#include <reborn/color.h>
#include <reborn/log.h>
#include <reborn/text.h>

/* Saturated and bright, so each stands out on the dark field; BLINK_COLOR_COUNT of them. */
static rb_color blink_square_color(u32 index, f32 alpha) {
    static const f32 srgb[BLINK_COLOR_COUNT][3] = {
        {0.95f, 0.30f, 0.30f}, /* red */
        {0.98f, 0.70f, 0.20f}, /* orange */
        {0.95f, 0.90f, 0.30f}, /* yellow */
        {0.35f, 0.85f, 0.45f}, /* green */
        {0.30f, 0.70f, 1.00f}, /* blue */
        {0.80f, 0.45f, 0.95f}, /* violet */
    };
    RB_ASSERT(index < BLINK_COLOR_COUNT);
    return rb_color_srgb(srgb[index][0], srgb[index][1], srgb[index][2], alpha);
}

/* ============================================================================
 * Kinds: each bonus has a color of its own, the squares one of the palette's
 * ========================================================================== */

const char *blink_kind_name(blink_kind kind) {
    switch (kind) {
    case BLINK_KIND_CHAIN:
        return "chain";
    case BLINK_KIND_SWARM:
        return "swarm";
    case BLINK_KIND_GOLD:
        return "gold";
    case BLINK_KIND_TRAP:
        return "trap";
    case BLINK_KIND_BOMB:
        return "bomb";
    case BLINK_KIND_HEART:
        return "heart";
    case BLINK_KIND_CLEAR:
        return "clear";
    case BLINK_KIND_COUNT:
        break;
    }
    return "unknown";
}

static rb_color blink_kind_color(blink_kind kind, u32 color, f32 alpha) {
    switch (kind) {
    case BLINK_KIND_GOLD:
        return rb_color_srgb(1.0f, 0.80f, 0.20f, alpha);
    case BLINK_KIND_TRAP:
        return rb_color_srgb(0.95f, 0.15f, 0.20f, alpha);
    case BLINK_KIND_BOMB:
        return rb_color_srgb(1.0f, 0.55f, 0.15f, alpha);
    case BLINK_KIND_HEART:
        return rb_color_srgb(1.0f, 0.40f, 0.60f, alpha);
    case BLINK_KIND_CLEAR:
        return rb_color_srgb(0.55f, 0.95f, 1.0f, alpha);
    case BLINK_KIND_CHAIN:
    case BLINK_KIND_SWARM:
    case BLINK_KIND_COUNT:
        break;
    }
    return blink_square_color(color, alpha);
}

/* ============================================================================
 * Effects (world units): what answers a click or a lost square
 * ========================================================================== */

#define BLINK_POP_TIME   0.30f /* seconds */
#define BLINK_MARK_TIME  0.25f
#define BLINK_LOST_TIME  0.50f
#define BLINK_BLAST_TIME 0.35f
#define BLINK_SCORE_TIME 0.80f
#define BLINK_COMBO_TIME 1.00f
#define BLINK_RISE       1.00f /* world units a popup climbs over its time */
#define BLINK_MARK_SIDE  0.30f /* world units, as it starts */
#define BLINK_OUTLINE    0.07f /* world units: 6 to 8 pixels from 720p to 1080p */
#define BLINK_FADE_TIME  0.25f /* seconds: a target fades out over its last ones */

/*
 * The shake (ADR 0043): what each blow adds to the trauma, how fast it
 * drains, how far it reaches (world units: 25 pixels at 1600 wide), how many
 * jolts a second.
 */
#define BLINK_BLOW_BOMB       0.35f
#define BLINK_BLOW_LOST       0.60f
#define BLINK_BLOW_CLEAR      0.80f
#define BLINK_DRAIN           1.20f /* trauma a second */
#define BLINK_SHAKE_OFFSET    0.25f
#define BLINK_SHAKE_FREQUENCY 15.0f

static f32 blink_effect_duration(blink_effect_type type) {
    switch (type) {
    case BLINK_EFFECT_POP:
        return BLINK_POP_TIME;
    case BLINK_EFFECT_MARK:
        return BLINK_MARK_TIME;
    case BLINK_EFFECT_LOST:
        return BLINK_LOST_TIME;
    case BLINK_EFFECT_BLAST:
        return BLINK_BLAST_TIME;
    case BLINK_EFFECT_SCORE:
        return BLINK_SCORE_TIME;
    case BLINK_EFFECT_COMBO:
        return BLINK_COMBO_TIME;
    case BLINK_EFFECT_NONE:
        break;
    }
    return 0.0f;
}

/* A free slot, or else the effect nearest its end: the newest is what the player just did. */
static void blink_effect_start(blink_view *view, blink_effect effect) {
    blink_effect *slot = &view->effects[0];
    f32           slot_done = 0.0f;
    for (u32 i = 0; i < BLINK_MAX_EFFECTS; ++i) {
        blink_effect *candidate = &view->effects[i];
        if (candidate->type == BLINK_EFFECT_NONE) {
            slot = candidate;
            break;
        }
        f32 done = candidate->age / blink_effect_duration(candidate->type);
        if (done > slot_done) {
            slot = candidate;
            slot_done = done;
        }
    }
    *slot = effect;
}

static rb_rect blink_rect_around(rb_vec2 center, f32 side) {
    return (rb_rect){center.x - side * 0.5f, center.y - side * 0.5f, side, side};
}

static rb_rect blink_rect_scaled(rb_rect rect, f32 scale) {
    rb_vec2 center = {rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f};
    return (rb_rect){center.x - rect.width * scale * 0.5f, center.y - rect.height * scale * 0.5f,
                     rect.width * scale, rect.height * scale};
}

/* Four strips that do not overlap, so a translucent outline has even corners. */
static void blink_draw_outline(rb_renderer *renderer, rb_rect rect, f32 thickness, rb_color color) {
    if (rect.width <= 2.0f * thickness || rect.height <= 2.0f * thickness) {
        rb_renderer_draw_quad(renderer, rect.x, rect.y, rect.width, rect.height, color);
        return;
    }
    f32 inner = rect.height - 2.0f * thickness;
    f32 right = rect.x + rect.width - thickness;
    rb_renderer_draw_quad(renderer, rect.x, rect.y, rect.width, thickness, color);
    rb_renderer_draw_quad(renderer, rect.x, rect.y + rect.height - thickness, rect.width, thickness,
                          color);
    rb_renderer_draw_quad(renderer, rect.x, rect.y + thickness, thickness, inner, color);
    rb_renderer_draw_quad(renderer, right, rect.y + thickness, thickness, inner, color);
}

static void blink_draw_effect(rb_renderer *renderer, const blink_effect *effect) {
    /* 0 as it starts, toward 1 as it ends. */
    f32 t = effect->age / blink_effect_duration(effect->type);
    f32 fade = 1.0f - t;
    switch (effect->type) {
    case BLINK_EFFECT_POP: {
        /* A white flash over its first 40%, the outline growing to 1.8 times. */
        f32 flash = 1.0f - t * 2.5f;
        if (flash > 0.0f) {
            rb_rect area = effect->area;
            rb_renderer_draw_quad(renderer, area.x, area.y, area.width, area.height,
                                  rb_color_srgb(1.0f, 1.0f, 1.0f, 0.7f * flash));
        }
        blink_draw_outline(renderer, blink_rect_scaled(effect->area, 1.0f + 0.8f * t),
                           BLINK_OUTLINE, blink_kind_color(effect->kind, effect->color, fade));
        break;
    }
    case BLINK_EFFECT_BLAST: {
        /*
         * Out to the radius over the first half, then fading there: what the
         * bomb, or the clear across the whole field, caught. In its color.
         */
        f32      radius = effect->area.width * 0.5f;
        f32      grow = t < 0.5f ? t * 2.0f : 1.0f;
        rb_vec2  center = {effect->area.x + radius, effect->area.y + radius};
        rb_color fill = blink_kind_color(effect->kind, 0, 0.25f * fade);
        rb_color ring = blink_kind_color(effect->kind, 0, fade);
        rb_renderer_draw_circle(
            renderer, &(rb_circle){.center = center, .radius = radius * grow, .color = fill});
        rb_renderer_draw_circle(renderer, &(rb_circle){.center = center,
                                                       .radius = radius * grow,
                                                       .thickness = BLINK_OUTLINE * 1.5f,
                                                       .color = ring});
        break;
    }
    case BLINK_EFFECT_MARK:
        blink_draw_outline(renderer, blink_rect_scaled(effect->area, 1.0f + 0.5f * t),
                           BLINK_OUTLINE * 0.6f, rb_color_srgb(1.0f, 1.0f, 1.0f, 0.8f * fade));
        break;
    case BLINK_EFFECT_LOST: {
        rb_rect area = effect->area;
        rb_renderer_draw_quad(renderer, area.x, area.y, area.width, area.height,
                              rb_color_srgb(0.95f, 0.20f, 0.20f, 0.45f * fade));
        blink_draw_outline(renderer, blink_rect_scaled(area, 1.0f + 0.4f * t), BLINK_OUTLINE,
                           rb_color_srgb(0.95f, 0.20f, 0.20f, fade));
        break;
    }
    case BLINK_EFFECT_SCORE:
    case BLINK_EFFECT_COMBO:
        /* Text, drawn with the HUD at whole pixels: blink_draw_popups. */
    case BLINK_EFFECT_NONE:
        break;
    }
}

/* Capped at 1: blows close together add up, never past the full shake. */
static void blink_view_blow(blink_view *view, f32 trauma) {
    view->trauma = fminf(1.0f, view->trauma + trauma);
}

/* A line in the log, an effect on the field, a blow to the camera. */
static void blink_view_event(blink_view *view, const blink_state *state, const blink_event *event) {
    switch (event->type) {
    case BLINK_EVENT_STARTED:
        RB_LOG_INFO("New game: %u lives", state->lives);
        break;
    case BLINK_EVENT_HIT:
        RB_LOG_INFO("%s %s: +%u (x%u), score %u", event->blasted ? "Blast" : "Hit",
                    blink_kind_name(event->kind), event->points, event->multiplier, state->score);
        if (event->kind == BLINK_KIND_CHAIN) {
            /* What checks the curve's constants: time against log2(distance / side + 1). */
            f32 side = state->tuning.kinds[BLINK_KIND_CHAIN].side;
            RB_LOG_DEBUG("Reached in %.2f s, %.2f away (%.2f bits)", (double)event->elapsed,
                         (double)event->travel, (double)log2f(event->travel / side + 1.0f));
        }
        if (event->kind == BLINK_KIND_HEART) {
            RB_LOG_INFO("A life back: %u", state->lives);
        }
        if (event->multiplier_up) {
            RB_LOG_INFO("Combo x%u", event->multiplier);
        }
        if (event->graced) {
            RB_LOG_DEBUG("Hit within the grace: outside the target as it is now");
        }
        blink_effect_start(view, (blink_effect){.type = BLINK_EFFECT_POP,
                                                .area = event->square,
                                                .kind = event->kind,
                                                .color = event->color});
        /* A trap cleared by a blast scores nothing: no "+0". */
        if (event->points > 0) {
            blink_effect_start(view, (blink_effect){.type = BLINK_EFFECT_SCORE,
                                                    .area = event->square,
                                                    .kind = event->kind,
                                                    .color = event->color,
                                                    .value = event->points});
        }
        if (event->multiplier_up) {
            blink_effect_start(view, (blink_effect){.type = BLINK_EFFECT_COMBO,
                                                    .area = event->square,
                                                    .value = event->multiplier});
        }
        if (event->kind == BLINK_KIND_BOMB || event->kind == BLINK_KIND_CLEAR) {
            /* A clear's wave reaches every corner of the field from wherever it was. */
            f32     radius = event->kind == BLINK_KIND_BOMB ? state->tuning.blast_radius
                                                            : rb_vec2_length(state->tuning.field);
            rb_rect square = event->square;
            rb_vec2 center = {square.x + square.width * 0.5f, square.y + square.height * 0.5f};
            blink_effect_start(view,
                               (blink_effect){.type = BLINK_EFFECT_BLAST,
                                              .area = blink_rect_around(center, 2.0f * radius),
                                              .kind = event->kind});
            blink_view_blow(view,
                            event->kind == BLINK_KIND_BOMB ? BLINK_BLOW_BOMB : BLINK_BLOW_CLEAR);
        }
        break;
    case BLINK_EVENT_CLICK_OUTSIDE:
        /* Debug only: a player clicks outside often; it only resets the combo. */
        RB_LOG_DEBUG("Click outside: %.2f from the nearest target, its side %.2f",
                     (double)event->distance, (double)event->square.width);
        blink_effect_start(
            view, (blink_effect){.type = BLINK_EFFECT_MARK,
                                 .area = blink_rect_around(event->point, BLINK_MARK_SIDE)});
        break;
    case BLINK_EVENT_TRAP:
        RB_LOG_INFO("Trap: %u %s left", state->lives, state->lives == 1 ? "life" : "lives");
        blink_effect_start(view, (blink_effect){.type = BLINK_EFFECT_LOST, .area = event->square});
        blink_view_blow(view, BLINK_BLOW_LOST);
        break;
    case BLINK_EVENT_EXPIRED:
        RB_LOG_INFO("Missed: %u %s left", state->lives, state->lives == 1 ? "life" : "lives");
        blink_effect_start(view, (blink_effect){.type = BLINK_EFFECT_LOST, .area = event->square});
        blink_view_blow(view, BLINK_BLOW_LOST);
        break;
    case BLINK_EVENT_VANISHED:
        RB_LOG_DEBUG("Gone: %s", blink_kind_name(event->kind));
        break;
    case BLINK_EVENT_LEVEL:
        RB_LOG_INFO("Level %u: score %u", event->level, state->score);
        break;
    case BLINK_EVENT_GAME_OVER:
        RB_LOG_INFO("Game over: score %u, best %u. Click or Space to play again", state->score,
                    state->best);
        break;
    }
}

rb_camera2d blink_view_camera(const blink_view *view, const rb_camera2d *camera) {
    RB_ASSERT(view != NULL && camera != NULL);
    return rb_camera2d_shake(camera, &(rb_camera2d_shake_desc){.trauma = view->trauma,
                                                               .time = view->shake_time,
                                                               .max_offset = BLINK_SHAKE_OFFSET,
                                                               .frequency = BLINK_SHAKE_FREQUENCY});
}

void blink_view_update(blink_view *view, const blink_state *state, const blink_events *events,
                       f32 dt) {
    RB_ASSERT(view != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(events != NULL);
    view->trauma = fmaxf(0.0f, view->trauma - BLINK_DRAIN * dt);
    view->shake_time += dt;
    for (u32 i = 0; i < BLINK_MAX_EFFECTS; ++i) {
        blink_effect *effect = &view->effects[i];
        if (effect->type == BLINK_EFFECT_NONE) {
            continue;
        }
        effect->age += dt;
        if (effect->age >= blink_effect_duration(effect->type)) {
            *effect = (blink_effect){0};
        }
    }
    /* In the order they happened within the step: the actions first, then the time. */
    for (u32 i = 0; i < events->count; ++i) {
        blink_view_event(view, state, &events->items[i]);
    }
}

/* ============================================================================
 * Field
 * ========================================================================== */

/* 0 to 1 and back, `hertz` times a second, from `age` seconds. */
static f32 blink_pulse(f32 age, f32 hertz) {
    return 0.5f + 0.5f * sinf(age * hertz * 2.0f * RB_PI);
}

/* A bar `length` long and `width` thick through `center`, turned by `rotation`. */
static void blink_draw_bar(rb_renderer *renderer, rb_vec2 center, f32 length, f32 width,
                           f32 rotation, rb_color color) {
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {center.x - length * 0.5f,
                                                            center.y - width * 0.5f, length, width},
                                                   .rotation = rotation,
                                                   .color = color});
}

/*
 * A target as it is now, each kind by its shape, not by color alone: the
 * chain's square, the one that costs a life, is the only solid square; a swarm
 * square a frame. The bonuses glow in their color, a halo breathing behind
 * them: gold a diamond inscribed in its square with a twinkling core; a heart
 * pink with a white cross, beating; a bomb dark, a faint ring at its blast's
 * reach and a core blinking faster as its time runs out, a fuse; a clear a
 * spinning white star. A trap black, a red X, its border throbbing. Animated
 * by the target's age, the rules' time: a replay shows them the same.
 */
static void blink_draw_target(const blink_state *state, const blink_target *target,
                              rb_renderer *renderer) {
    rb_rect r = blink_target_rect(state, target);
    f32     s = r.width;
    if (s <= 0.0f) {
        return;
    }
    /* Fading out over its last moments: the end is announced, not a surprise at 40%. */
    f32      alpha = rb_clamp(target->remaining / BLINK_FADE_TIME, 0.0f, 1.0f);
    rb_color color = blink_kind_color(target->kind, target->color, alpha);
    rb_color white = rb_color_srgb(1.0f, 1.0f, 1.0f, alpha);
    rb_vec2  center = target->center;
    f32      age = target->lifetime - target->remaining;
    bool     bonus = target->kind == BLINK_KIND_GOLD || target->kind == BLINK_KIND_HEART ||
                     target->kind == BLINK_KIND_BOMB || target->kind == BLINK_KIND_CLEAR;
    if (bonus) {
        /* Two discs, the outer one fainter: a glow that thins out, not a coin. */
        f32 glow = (0.06f + 0.12f * blink_pulse(age, 1.5f)) * alpha;
        for (u32 i = 0; i < 2; ++i) {
            rb_renderer_draw_circle(renderer, &(rb_circle){.center = center,
                                                           .radius = s * (i == 0 ? 0.95f : 0.75f),
                                                           .color = blink_kind_color(
                                                               target->kind, target->color, glow)});
        }
    }
    switch (target->kind) {
    case BLINK_KIND_CHAIN:
    case BLINK_KIND_COUNT:
        rb_renderer_draw_quad(renderer, r.x, r.y, s, s, color);
        break;
    case BLINK_KIND_SWARM:
        blink_draw_outline(renderer, r, s * 0.25f, color);
        break;
    case BLINK_KIND_GOLD: {
        /* Its corners on the square's edges: no part outside what a click can take. */
        f32 d = s * 0.7071f;
        rb_renderer_draw_sprite(
            renderer, &(rb_sprite){.rect = {center.x - d * 0.5f, center.y - d * 0.5f, d, d},
                                   .rotation = RB_PI / 4.0f,
                                   .color = color});
        rb_renderer_draw_circle(renderer,
                                &(rb_circle){.center = center,
                                             .radius = s * (0.08f + 0.08f * blink_pulse(age, 3.0f)),
                                             .color = rb_color_srgb(1.0f, 0.97f, 0.8f, alpha)});
        break;
    }
    case BLINK_KIND_HEART: {
        /* A beat, once and a half a second: a quick swell, then rest; within the click margin. */
        f32 beat = blink_pulse(age, 1.5f);
        f32 b = s * (1.0f + 0.08f * beat * beat * beat);
        rb_renderer_draw_quad(renderer, center.x - b * 0.5f, center.y - b * 0.5f, b, b, color);
        rb_renderer_draw_quad(renderer, center.x - b * 0.3f, center.y - b * 0.09f, b * 0.6f,
                              b * 0.18f, white);
        rb_renderer_draw_quad(renderer, center.x - b * 0.09f, center.y - b * 0.3f, b * 0.18f,
                              b * 0.6f, white);
        break;
    }
    case BLINK_KIND_BOMB: {
        /*
         * A fuse: 2 blinks a second at first, 10 at the end. The phase is the
         * integral of the rising frequency, so the blinking speeds up smoothly.
         */
        f32 spent = target->lifetime > 0.0f ? age / target->lifetime : 1.0f;
        f32 phase = age * (2.0f + 4.0f * spent);
        f32 spark = sinf(phase * 2.0f * RB_PI) > 0.0f ? 1.0f : 0.35f;
        rb_renderer_draw_circle(
            renderer, &(rb_circle){.center = center,
                                   .radius = state->tuning.blast_radius,
                                   .thickness = 0.03f,
                                   .color = blink_kind_color(target->kind, 0, 0.25f * alpha)});
        rb_renderer_draw_quad(renderer, r.x, r.y, s, s, rb_color_srgb(0.16f, 0.16f, 0.20f, alpha));
        blink_draw_outline(renderer, r, BLINK_OUTLINE, color);
        rb_renderer_draw_circle(
            renderer, &(rb_circle){.center = center,
                                   .radius = s * 0.2f,
                                   .color = blink_kind_color(target->kind, 0, alpha * spark)});
        break;
    }
    case BLINK_KIND_CLEAR: {
        /* Four rays turning half a turn a second around a white core. */
        f32 spin = age * RB_PI;
        for (u32 i = 0; i < 2; ++i) {
            blink_draw_bar(renderer, center, s * 1.1f, s * 0.16f, spin + (f32)i * RB_PI * 0.5f,
                           color);
        }
        rb_renderer_draw_circle(
            renderer, &(rb_circle){.center = center, .radius = s * 0.24f, .color = white});
        break;
    }
    case BLINK_KIND_TRAP: {
        rb_color danger =
            blink_kind_color(target->kind, 0, alpha * (0.5f + 0.5f * blink_pulse(age, 2.0f)));
        rb_renderer_draw_quad(renderer, r.x, r.y, s, s, rb_color_srgb(0.04f, 0.04f, 0.05f, alpha));
        blink_draw_outline(renderer, r, BLINK_OUTLINE * 1.5f, danger);
        blink_draw_bar(renderer, center, s * 0.75f, s * 0.12f, RB_PI / 4.0f, color);
        blink_draw_bar(renderer, center, s * 0.75f, s * 0.12f, -RB_PI / 4.0f, color);
        break;
    }
    }
}

/* The world, through the camera: the field, the effects and, while playing, the targets. */
static void blink_draw_field(const blink_view *view, const blink_state *state,
                             const rb_camera2d *camera, rb_renderer *renderer) {
    bool over = state->phase == BLINK_PHASE_GAME_OVER;
    rb_renderer_set_camera(renderer, camera);
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, state->tuning.field.x, state->tuning.field.y,
                          over ? rb_color_srgb(0.25f, 0.05f, 0.06f, 1.0f)
                               : rb_color_srgb(0.07f, 0.08f, 0.11f, 1.0f));
    /* Under the targets: the new ones, elsewhere, are what to click next. */
    for (u32 i = 0; i < BLINK_MAX_EFFECTS; ++i) {
        blink_draw_effect(renderer, &view->effects[i]);
    }
    /*
     * Drawn as the last step left them: alpha would let them shrink between
     * steps, but at 60 steps per second the difference is below a pixel. In
     * spawn order: the one a click takes is on top.
     */
    for (u32 i = 0; i < state->target_count; ++i) {
        blink_draw_target(state, &state->targets[i], renderer);
    }
    rb_renderer_set_camera(renderer, NULL);
}

/* ============================================================================
 * HUD (ADR 0021, G1)
 *
 * Window pixels, anchored to the window's edges and center. Every size below
 * is in pixels of the builtin font, times the HUD's scale: whole numbers
 * times a whole number, from whole-pixel anchors, so the text stays sharp.
 * ========================================================================== */

#define BLINK_HUD_DESIGN_HEIGHT 180.0f /* window pixels per step of scale (ADR 0031) */
#define BLINK_HUD_MARGIN        6.0f   /* from the window's edges */
#define BLINK_TEXT              8.0f   /* a line: the builtin font's own height */
#define BLINK_TITLE_TEXT        16.0f
#define BLINK_PIP_SIDE          7.0f /* as tall as the capitals beside it */
#define BLINK_PIP_STEP          10.0f
#define BLINK_LOGO_CELL         4.0f /* a square of 3 and a gap of 1 */
#define BLINK_PROMPT_PERIOD     1.0f /* seconds: "PRESS SPACE" shows for the first half */

typedef struct blink_hud {
    rb_renderer   *renderer;
    const rb_font *font;
    f32            unit;   /* window pixels per font pixel */
    rb_vec2        size;   /* the window, in pixels */
    rb_vec2        center; /* rounded down to a whole pixel */
} blink_hud;

/* Text at `size` font pixels in `color`, anchored at `at` in window pixels. */
static void blink_hud_print(const blink_hud *hud, rb_vec2 at, f32 size, rb_text_align_x align_x,
                            rb_text_align_y align_y, rb_color color, const char *text) {
    rb_text_style style = {.font = hud->font,
                           .size = size * hud->unit,
                           .color = color,
                           .align_x = align_x,
                           .align_y = align_y};
    rb_text_draw(hud->renderer, at.x, at.y, &style, text);
}

/* White text, faded by `alpha`. */
static void blink_hud_text(const blink_hud *hud, rb_vec2 at, f32 size, rb_text_align_x align_x,
                           rb_text_align_y align_y, f32 alpha, const char *text) {
    blink_hud_print(hud, at, size, align_x, align_y, rb_color_srgb(1.0f, 1.0f, 1.0f, alpha), text);
}

/* The logo's letters, 5x5 cells each: a square per '#'. */
#define BLINK_LOGO_LETTERS 5u
static const char blink_logo[BLINK_LOGO_LETTERS][5][6] = {
    {"####.", "#...#", "####.", "#...#", "####."}, /* B */
    {"#....", "#....", "#....", "#....", "#####"}, /* L */
    {"#####", "..#..", "..#..", "..#..", "#####"}, /* I */
    {"#...#", "##..#", "#.#.#", "#..##", "#...#"}, /* N */
    {"#...#", "#..#.", "###..", "#..#.", "#...#"}, /* K */
};

/* "BLINK" made of squares, centered on `center`, each letter in one of the squares' colors. */
static void blink_draw_logo(const blink_hud *hud, rb_vec2 center) {
    const f32 cell = BLINK_LOGO_CELL * hud->unit;
    /* 5 cells per letter and one between letters: 29 cells, 116 font pixels. */
    const f32 width = (f32)(BLINK_LOGO_LETTERS * 6 - 1) * cell;
    const f32 left = center.x - width * 0.5f;
    const f32 top = center.y - 2.5f * cell;
    for (u32 letter = 0; letter < BLINK_LOGO_LETTERS; ++letter) {
        rb_color color = blink_square_color(letter, 1.0f);
        for (u32 row = 0; row < 5; ++row) {
            for (u32 col = 0; col < 5; ++col) {
                if (blink_logo[letter][row][col] == '#') {
                    rb_renderer_draw_quad(hud->renderer, left + (f32)(letter * 6 + col) * cell,
                                          top + (f32)row * cell, cell - hud->unit, cell - hud->unit,
                                          color);
                }
            }
        }
    }
}

static void blink_draw_title(const blink_state *state, const blink_hud *hud) {
    f32 u = hud->unit;
    f32 cx = hud->center.x;
    f32 cy = hud->center.y;
    blink_draw_logo(hud, (rb_vec2){cx, cy - 16.0f * u});
    blink_hud_text(hud, (rb_vec2){cx, cy + 14.0f * u}, BLINK_TEXT, RB_TEXT_CENTER, RB_TEXT_MIDDLE,
                   0.6f, "CLICK THE SQUARES");
    /* The rules' clock, not the wall clock: a replay blinks the same way. */
    f32 cycle = state->phase_time / BLINK_PROMPT_PERIOD;
    if (cycle - (f32)(u32)cycle < 0.5f) {
        blink_hud_text(hud, (rb_vec2){cx, cy + 30.0f * u}, BLINK_TEXT, RB_TEXT_CENTER,
                       RB_TEXT_MIDDLE, 1.0f, "PRESS SPACE");
    }
}

/* The multiplier's yellow: in the HUD and rising from the hit that raised it. */
static rb_color blink_combo_color(f32 alpha) {
    return rb_color_srgb(1.0f, 0.85f, 0.3f, alpha);
}

/*
 * The points and the multipliers rising from the targets hit: world positions
 * through the camera, then text at whole pixels like the rest of the HUD. Up
 * fast, then slowing (ease-out), fading over the second half.
 */
static void blink_draw_popups(const blink_view *view, const rb_camera2d *camera,
                              const blink_hud *hud) {
    for (u32 i = 0; i < BLINK_MAX_EFFECTS; ++i) {
        const blink_effect *effect = &view->effects[i];
        bool                combo = effect->type == BLINK_EFFECT_COMBO;
        if (effect->type != BLINK_EFFECT_SCORE && !combo) {
            continue;
        }
        f32     t = effect->age / blink_effect_duration(effect->type);
        f32     rise = BLINK_RISE * (1.0f - (1.0f - t) * (1.0f - t));
        f32     alpha = t < 0.5f ? 1.0f : 2.0f * (1.0f - t);
        rb_rect area = effect->area;
        /* The multiplier starts above the target, clear of its points. */
        rb_vec2 world = {area.x + area.width * 0.5f, area.y - rise - (combo ? 0.6f : 0.0f)};
        char    text[16];
        snprintf(text, sizeof(text), combo ? "x%u" : "+%u", effect->value);
        f32 size = combo ? BLINK_TITLE_TEXT : BLINK_TEXT;
        /* Inside the window, at whole pixels: a target on the edge keeps its text in sight. */
        rb_vec2 extent =
            rb_text_measure(&(rb_text_style){.font = hud->font, .size = size * hud->unit}, text);
        rb_vec2 at = rb_camera2d_world_to_screen(camera, hud->size, world);
        at.x = floorf(rb_clamp(at.x, extent.x * 0.5f, hud->size.x - extent.x * 0.5f));
        at.y = floorf(rb_clamp(at.y, extent.y, hud->size.y));
        rb_color color =
            combo ? blink_combo_color(alpha) : blink_kind_color(effect->kind, effect->color, alpha);
        blink_hud_print(hud, at, size, RB_TEXT_CENTER, RB_TEXT_BOTTOM, color, text);
    }
}

/*
 * The score and the multiplier (from x2) in the top left corner, the level in
 * the middle, a pip per life in the top right one: room for max_lives, the
 * ones not held faded.
 */
static void blink_draw_status(const blink_state *state, const blink_hud *hud) {
    f32  u = hud->unit;
    f32  margin = BLINK_HUD_MARGIN * u;
    char line[32];
    snprintf(line, sizeof(line), "SCORE %u", state->score);
    blink_hud_text(hud, (rb_vec2){margin, margin}, BLINK_TEXT, RB_TEXT_LEFT, RB_TEXT_TOP, 1.0f,
                   line);
    u32 multiplier = blink_multiplier(state);
    if (multiplier > 1) {
        snprintf(line, sizeof(line), "x%u", multiplier);
        blink_hud_print(hud, (rb_vec2){margin, margin + 2.0f * BLINK_TEXT * u}, BLINK_TEXT,
                        RB_TEXT_LEFT, RB_TEXT_TOP, blink_combo_color(1.0f), line);
    }
    snprintf(line, sizeof(line), "LEVEL %u", state->level);
    blink_hud_text(hud, (rb_vec2){hud->center.x, margin}, BLINK_TEXT, RB_TEXT_CENTER, RB_TEXT_TOP,
                   0.6f, line);

    /* n pips and the n - 1 gaps between them, ending at the right margin. */
    u32 lives = state->tuning.max_lives;
    f32 row = (f32)lives * BLINK_PIP_STEP - (BLINK_PIP_STEP - BLINK_PIP_SIDE);
    f32 left = hud->size.x - margin - row * u;
    for (u32 i = 0; i < lives; ++i) {
        rb_color color = i < state->lives ? rb_color_srgb(0.95f, 0.95f, 0.95f, 1.0f)
                                          : rb_color_srgb(1.0f, 1.0f, 1.0f, 0.15f);
        rb_renderer_draw_quad(hud->renderer, left + (f32)i * BLINK_PIP_STEP * u, margin,
                              BLINK_PIP_SIDE * u, BLINK_PIP_SIDE * u, color);
    }
}

/* Over the dark red field: the final score and, once a click may restart, how to. */
static void blink_draw_game_over(const blink_state *state, const blink_hud *hud) {
    f32  u = hud->unit;
    f32  cx = hud->center.x;
    f32  cy = hud->center.y;
    char summary[64];
    snprintf(summary, sizeof(summary), "SCORE %u  BEST %u", state->score, state->best);
    blink_hud_text(hud, (rb_vec2){cx, cy - 14.0f * u}, BLINK_TITLE_TEXT, RB_TEXT_CENTER,
                   RB_TEXT_MIDDLE, 1.0f, "GAME OVER");
    blink_hud_text(hud, (rb_vec2){cx, cy + 6.0f * u}, BLINK_TEXT, RB_TEXT_CENTER, RB_TEXT_MIDDLE,
                   1.0f, summary);
    if (state->phase_time >= state->tuning.restart_delay) {
        blink_hud_text(hud, (rb_vec2){cx, cy + 22.0f * u}, BLINK_TEXT, RB_TEXT_CENTER,
                       RB_TEXT_MIDDLE, 0.6f, "CLICK OR SPACE");
    }
}

/* Before a game's first square: where to look, and that it is about to start. */
static void blink_draw_ready(const blink_hud *hud) {
    blink_hud_text(hud, hud->center, BLINK_TITLE_TEXT, RB_TEXT_CENTER, RB_TEXT_MIDDLE, 1.0f,
                   "READY");
}

/* Between two levels, over the empty field: the one about to begin. */
static void blink_draw_level(const blink_state *state, const blink_hud *hud) {
    char line[32];
    snprintf(line, sizeof(line), "LEVEL %u", state->level);
    blink_hud_text(hud, hud->center, BLINK_TITLE_TEXT, RB_TEXT_CENTER, RB_TEXT_MIDDLE, 1.0f, line);
}

void blink_view_draw(const blink_view *view, const blink_state *state, const rb_camera2d *camera,
                     const rb_font *font, rb_vec2 target, rb_renderer *renderer) {
    RB_ASSERT(view != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(camera != NULL);
    RB_ASSERT(font != NULL);
    blink_draw_field(view, state, camera, renderer);

    blink_hud hud = {
        .renderer = renderer,
        .font = font,
        .unit = rb_text_pixel_scale(target.y, BLINK_HUD_DESIGN_HEIGHT),
        .size = target,
        .center = {(f32)(u32)(target.x * 0.5f), (f32)(u32)(target.y * 0.5f)},
    };
    switch (state->phase) {
    case BLINK_PHASE_TITLE:
        blink_draw_title(state, &hud);
        break;
    case BLINK_PHASE_READY:
        blink_draw_status(state, &hud);
        blink_draw_ready(&hud);
        break;
    case BLINK_PHASE_PLAYING:
        blink_draw_status(state, &hud);
        break;
    case BLINK_PHASE_LEVEL:
        blink_draw_status(state, &hud);
        blink_draw_level(state, &hud);
        break;
    case BLINK_PHASE_GAME_OVER:
        blink_draw_game_over(state, &hud);
        break;
    }
    blink_draw_popups(view, camera, &hud);
}

/* ============================================================================
 * Icon
 * ========================================================================== */

/* Inside the square [lo, hi] x [lo, hi] with corners rounded by `radius`. */
static bool in_rounded_square(f32 x, f32 y, f32 lo, f32 hi, f32 radius) {
    /* The nearest point of the square shrunk by the radius: within it, the distance is 0. */
    f32 cx = rb_clamp(x, lo + radius, hi - radius);
    f32 cy = rb_clamp(y, lo + radius, hi - radius);
    f32 dx = x - cx;
    f32 dy = y - cy;
    return dx * dx + dy * dy <= radius * radius;
}

/*
 * Each pixel is sampled 4x4 times: the share of samples inside the tile is
 * its alpha, so the rounded corners fade instead of stepping, even at 16
 * pixels. Colors are sRGB bytes, as rb_image wants them.
 */
#define ICON_SAMPLES 4u

void blink_view_draw_icon(u32 side, u8 *pixels) {
    RB_ASSERT(side > 0 && pixels != NULL);
    static const u8 tile[3] = {24, 27, 38};
    static const u8 border[3] = {96, 104, 132};
    static const u8 square[3] = {250, 179, 51}; /* the palette's orange */
    const f32       s = (f32)side;
    const f32       radius = s * 0.2f;
    const f32       edge = s / 16.0f; /* the border: 1 pixel at 16, 4 at 64 */
    const f32       half_square = s * 0.25f;

    for (u32 y = 0; y < side; ++y) {
        for (u32 x = 0; x < side; ++x) {
            u32 sum[3] = {0};
            u32 covered = 0;
            for (u32 sy = 0; sy < ICON_SAMPLES; ++sy) {
                for (u32 sx = 0; sx < ICON_SAMPLES; ++sx) {
                    /* The sample's center inside the pixel. */
                    f32 px = (f32)x + ((f32)sx + 0.5f) / (f32)ICON_SAMPLES;
                    f32 py = (f32)y + ((f32)sy + 0.5f) / (f32)ICON_SAMPLES;
                    if (!in_rounded_square(px, py, 0.0f, s, radius)) {
                        continue;
                    }
                    const u8 *color = border;
                    if (px >= s * 0.5f - half_square && px <= s * 0.5f + half_square &&
                        py >= s * 0.5f - half_square && py <= s * 0.5f + half_square) {
                        color = square;
                    } else if (in_rounded_square(px, py, edge, s - edge, radius - edge)) {
                        color = tile;
                    }
                    sum[0] += color[0];
                    sum[1] += color[1];
                    sum[2] += color[2];
                    ++covered;
                }
            }
            u8 *p = &pixels[(y * side + x) * 4];
            /* Straight alpha: the color of the covered samples, their share as alpha. */
            for (u32 c = 0; c < 3; ++c) {
                p[c] = covered > 0 ? (u8)(sum[c] / covered) : 0;
            }
            p[3] = (u8)(covered * 255u / (ICON_SAMPLES * ICON_SAMPLES));
        }
    }
}
