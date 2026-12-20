/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The look of Blink: its effects and shake, the field, the HUD and the title's pages, the icon. */
#include "blink_view.h"

#include "blink_input.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/core/color.h>
#include <reborn/core/log.h>
#include <reborn/core/random.h>
#include <reborn/text/text.h>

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

static rb_color blink_white(f32 alpha) {
    return rb_color_srgb(1.0f, 1.0f, 1.0f, alpha);
}

/* ============================================================================
 * Kinds: each bonus has a color of its own, the squares one of the palette's
 * ========================================================================== */

rb_string blink_kind_name(blink_kind kind) {
    switch (kind) {
    case BLINK_KIND_CHAIN:
        return RB_STRING("chain");
    case BLINK_KIND_SWARM:
        return RB_STRING("swarm");
    case BLINK_KIND_GOLD:
        return RB_STRING("gold");
    case BLINK_KIND_TRAP:
        return RB_STRING("trap");
    case BLINK_KIND_BOMB:
        return RB_STRING("bomb");
    case BLINK_KIND_HEART:
        return RB_STRING("heart");
    case BLINK_KIND_CLEAR:
        return RB_STRING("clear");
    case BLINK_KIND_WAVE:
        return RB_STRING("wave");
    case BLINK_KIND_HOURGLASS:
        return RB_STRING("hourglass");
    case BLINK_KIND_COUNT:
        break;
    }
    return RB_STRING("unknown");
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
    case BLINK_KIND_HOURGLASS:
        return rb_color_srgb(0.78f, 0.66f, 1.0f, alpha);
    case BLINK_KIND_CHAIN:
    case BLINK_KIND_SWARM:
    case BLINK_KIND_WAVE:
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
 * The shake: what each blow adds to the trauma, how fast it drains, how far
 * it reaches (world units: 25 pixels at 1600 wide), how many jolts a second.
 * It is the trauma's square: small blows barely move the screen, big ones jolt
 * it, and it fades out smoothly.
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
    rb_vec2 center = rb_rect_center(rect);
    return (rb_rect){center.x - rect.width * scale * 0.5f, center.y - rect.height * scale * 0.5f,
                     rect.width * scale, rect.height * scale};
}

static void blink_draw_outline(rb_renderer *renderer, rb_rect rect, f32 thickness, rb_color color) {
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = rect, .border_width = thickness, .border_color = color});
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
                                  blink_white(0.7f * flash));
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
                           BLINK_OUTLINE * 0.6f, blink_white(0.8f * fade));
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
        RB_LOG_INFO("%s " RB_STRING_FMT ": +%u (x%u), score %u", event->blasted ? "Blast" : "Hit",
                    RB_STRING_ARG(blink_kind_name(event->kind)), event->points, event->multiplier,
                    state->score);
        if (event->kind == BLINK_KIND_CHAIN) {
            /* What checks the curve's constants: time against log2(distance / side + 1). */
            f32 side = state->tuning.kinds[BLINK_KIND_CHAIN].side;
            RB_LOG_DEBUG("Reached in %.2f s, %.2f away (%.2f bits)", (double)event->elapsed,
                         (double)event->travel, (double)log2f(event->travel / side + 1.0f));
        }
        if (event->kind == BLINK_KIND_HEART) {
            RB_LOG_INFO("A life back: %u", state->lives);
        }
        if (event->kind == BLINK_KIND_HOURGLASS) {
            RB_LOG_INFO("Slow time: %.1f s at %.0f%%", (double)state->slow_left,
                        (double)(state->tuning.slow_factor * 100.0f));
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
            /* A clear's ring reaches every corner of the field from wherever it was. */
            f32     radius = event->kind == BLINK_KIND_BOMB ? state->tuning.blast_radius
                                                            : rb_vec2_length(state->tuning.field);
            rb_vec2 center = rb_rect_center(event->square);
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
        if (event->combo_lost) {
            RB_LOG_INFO("Missed " RB_STRING_FMT ": combo lost",
                        RB_STRING_ARG(blink_kind_name(event->kind)));
        } else {
            RB_LOG_DEBUG("Gone: " RB_STRING_FMT, RB_STRING_ARG(blink_kind_name(event->kind)));
        }
        break;
    case BLINK_EVENT_LEVEL:
        RB_LOG_INFO("Level %u: score %u", event->level, state->score);
        break;
    case BLINK_EVENT_GAME_OVER:
        RB_LOG_INFO("Game over: score %u, best %u%s. Click or Space to play again", state->score,
                    state->progress.best, event->new_best ? " (new best)" : "");
        RB_LOG_INFO("Coins: +%u, %u in all", event->coins, state->progress.coins);
        break;
    case BLINK_EVENT_BOUGHT:
        RB_LOG_INFO("Bought " RB_STRING_FMT ": %u coins, %u left",
                    RB_STRING_ARG(blink_item_name(event->item)), event->coins,
                    state->progress.coins);
        break;
    case BLINK_EVENT_SWITCHED:
        RB_LOG_INFO("Switched " RB_STRING_FMT " %s", RB_STRING_ARG(blink_item_name(event->item)),
                    event->on ? "on" : "off");
        break;
    case BLINK_EVENT_PAUSED:
        RB_LOG_INFO("Paused");
        break;
    case BLINK_EVENT_RESUMED:
        RB_LOG_INFO("Resumed: READY, then the time runs");
        break;
    }
}

rb_camera2d blink_view_camera(const blink_view *view, const rb_camera2d *camera) {
    RB_ASSERT(view != NULL && camera != NULL);
    f32         reach = BLINK_SHAKE_OFFSET * view->trauma * view->trauma;
    f32         x = view->shake_time * BLINK_SHAKE_FREQUENCY;
    rb_camera2d shaken = *camera;
    /* A line of noise each: the axes wander apart, not along a diagonal. */
    shaken.center.x += reach * rb_noise_1d(0, x);
    shaken.center.y += reach * rb_noise_1d(1, x);
    return shaken;
}

void blink_view_update(blink_view *view, const blink_state *state, const blink_events *events,
                       f32 dt) {
    RB_ASSERT(view != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(events != NULL);
    /* Paused, the effects hold where they are, like everything else. */
    if (!state->paused) {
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
 * Strips a bulb is drawn in: few draws, and small steps on a bulb of 12 pixels
 * (the legend's) to 35 (the field's) at 720p.
 */
#define BLINK_HOURGLASS_STRIPS 6u

/*
 * An hourglass in the square `r`: a cap at the top and the bottom, between
 * them two bulbs of faint glass narrowing to a neck, made of strips (quads
 * only: no triangles to draw). The sand, solid, fills the top bulb's lower
 * part and runs into the bottom one as `spent` goes from 0 to 1.
 */
static void blink_draw_hourglass(rb_renderer *renderer, rb_rect r, rb_color color, f32 spent) {
    f32      s = r.width;
    f32      cap = s * 0.1f;
    rb_color glass = color;
    glass.a *= 0.3f;
    rb_renderer_draw_quad(renderer, r.x + s * 0.1f, r.y, s * 0.8f, cap, color);
    rb_renderer_draw_quad(renderer, r.x + s * 0.1f, r.y + s - cap, s * 0.8f, cap, color);
    spent = rb_clamp(spent, 0.0f, 1.0f);
    f32 bulb = (s - 2.0f * cap) * 0.5f;
    f32 strip = bulb / (f32)BLINK_HOURGLASS_STRIPS;
    for (u32 i = 0; i < BLINK_HOURGLASS_STRIPS; ++i) {
        /* 0 at the cap, 1 at the neck: from 0.7 of the side down to 0.12. */
        f32 depth = ((f32)i + 0.5f) / (f32)BLINK_HOURGLASS_STRIPS;
        f32 width = s * (0.7f - 0.58f * depth);
        f32 x = r.x + (s - width) * 0.5f;
        f32 top = r.y + cap + (f32)i * strip;
        f32 bottom = r.y + s - cap - (f32)(i + 1) * strip;
        /* The top bulb's sand sits on the neck, the bottom's on the cap: both fill from below. */
        bool top_sand = depth > spent;
        bool bottom_sand = depth < spent;
        rb_renderer_draw_quad(renderer, x, top, width, strip, top_sand ? color : glass);
        rb_renderer_draw_quad(renderer, x, bottom, width, strip, bottom_sand ? color : glass);
    }
}

/*
 * How a kind is drawn: in a square, at an age (its animations) out of a
 * lifetime (a bomb's fuse speeds up over it), faded by alpha; a bomb's ring at
 * blast_radius. A target in play is one, the title's legend another.
 */
typedef struct blink_look {
    blink_kind kind;
    u32        color; /* CHAIN, SWARM: the palette's index */
    rb_rect    rect;
    f32        age;
    f32        lifetime;
    f32        alpha;
    f32        blast_radius;
} blink_look;

/*
 * A kind as it looks now, each told by its shape, not by color alone. Solid
 * squares cost a life when missed: the chain's and a wave's; a swarm's square
 * is a frame. The bonuses glow in their color, a halo breathing behind them:
 * gold a diamond inscribed in its square with a twinkling core; a heart pink
 * with a white cross, beating; a bomb dark, a faint ring at its blast's reach
 * and a core blinking faster as its time runs out, a fuse; a clear a spinning
 * star; an hourglass lavender, its sand running down with its time. A trap is
 * black, with a red X and a throbbing border. Animated by the age, the rules'
 * time: a replay shows them the same.
 */
static void blink_draw_look(rb_renderer *renderer, const blink_look *look) {
    rb_rect r = look->rect;
    f32     s = r.width;
    if (s <= 0.0f) {
        return;
    }
    f32      alpha = look->alpha;
    rb_color color = blink_kind_color(look->kind, look->color, alpha);
    rb_color white = blink_white(alpha);
    rb_vec2  center = {r.x + s * 0.5f, r.y + s * 0.5f};
    f32      age = look->age;
    bool     bonus = look->kind == BLINK_KIND_GOLD || look->kind == BLINK_KIND_HEART ||
                     look->kind == BLINK_KIND_BOMB || look->kind == BLINK_KIND_CLEAR ||
                     look->kind == BLINK_KIND_HOURGLASS;
    if (bonus) {
        /* Two discs, the outer one fainter: a glow that thins out, not a coin. */
        f32 glow = (0.06f + 0.12f * blink_pulse(age, 1.5f)) * alpha;
        for (u32 i = 0; i < 2; ++i) {
            rb_renderer_draw_circle(
                renderer, &(rb_circle){.center = center,
                                       .radius = s * (i == 0 ? 0.95f : 0.75f),
                                       .color = blink_kind_color(look->kind, look->color, glow)});
        }
    }
    switch (look->kind) {
    /* Solid: to click, or a life goes. */
    case BLINK_KIND_CHAIN:
    case BLINK_KIND_WAVE:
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
        /* Three beats every two seconds: a quick swell, then rest; within the click margin. */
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
        f32 spent = look->lifetime > 0.0f ? age / look->lifetime : 1.0f;
        f32 phase = age * (2.0f + 4.0f * spent);
        f32 spark = sinf(phase * 2.0f * RB_PI) > 0.0f ? 1.0f : 0.35f;
        rb_renderer_draw_circle(
            renderer, &(rb_circle){.center = center,
                                   .radius = look->blast_radius,
                                   .thickness = 0.03f,
                                   .color = blink_kind_color(look->kind, 0, 0.25f * alpha)});
        rb_renderer_draw_sprite(renderer,
                                &(rb_sprite){.rect = r,
                                             .color = rb_color_srgb(0.16f, 0.16f, 0.20f, alpha),
                                             .border_width = BLINK_OUTLINE,
                                             .border_color = color});
        rb_renderer_draw_circle(
            renderer, &(rb_circle){.center = center,
                                   .radius = s * 0.2f,
                                   .color = blink_kind_color(look->kind, 0, alpha * spark)});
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
    case BLINK_KIND_HOURGLASS:
        blink_draw_hourglass(renderer, r, color,
                             look->lifetime > 0.0f ? age / look->lifetime : 1.0f);
        break;
    case BLINK_KIND_TRAP: {
        rb_color danger =
            blink_kind_color(look->kind, 0, alpha * (0.5f + 0.5f * blink_pulse(age, 2.0f)));
        rb_renderer_draw_sprite(renderer,
                                &(rb_sprite){.rect = r,
                                             .color = rb_color_srgb(0.04f, 0.04f, 0.05f, alpha),
                                             .border_width = BLINK_OUTLINE * 1.5f,
                                             .border_color = danger});
        blink_draw_bar(renderer, center, s * 0.75f, s * 0.12f, RB_PI / 4.0f, color);
        blink_draw_bar(renderer, center, s * 0.75f, s * 0.12f, -RB_PI / 4.0f, color);
        break;
    }
    }
}

/* Fading out over its last moments: the end is announced, not a surprise at 40%. */
static void blink_draw_target(const blink_state *state, const blink_target *target,
                              rb_renderer *renderer) {
    blink_draw_look(
        renderer, &(blink_look){.kind = target->kind,
                                .color = target->color,
                                .rect = blink_target_rect(state, target),
                                .age = target->lifetime - target->remaining,
                                .lifetime = target->lifetime,
                                .alpha = rb_clamp(target->remaining / BLINK_FADE_TIME, 0.0f, 1.0f),
                                .blast_radius = state->tuning.blast_radius});
}

/* The world, through the camera: the field, the effects and, while playing, the targets. */
static void blink_draw_field(const blink_view *view, const blink_state *state,
                             const rb_camera2d *camera, rb_renderer *renderer) {
    bool over = state->phase == BLINK_PHASE_GAME_OVER;
    rb_renderer_set_camera(renderer, camera);
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, state->tuning.field.x, state->tuning.field.y,
                          over ? rb_color_srgb(0.25f, 0.05f, 0.06f, 1.0f)
                               : rb_color_srgb(0.07f, 0.08f, 0.11f, 1.0f));
    /* Paused, the field is empty: a player must not aim while time stands still. */
    if (state->paused) {
        rb_renderer_set_camera(renderer, NULL);
        return;
    }
    /*
     * Slow time: the field takes the hourglass's color, fading over its last
     * second, so the player sees the time come back before it does.
     */
    if (state->slow_left > 0.0f && state->phase == BLINK_PHASE_PLAYING) {
        rb_renderer_draw_quad(
            renderer, 0.0f, 0.0f, state->tuning.field.x, state->tuning.field.y,
            blink_kind_color(BLINK_KIND_HOURGLASS, 0, 0.05f * fminf(state->slow_left, 1.0f)));
    }
    /* Under the targets: the new ones, elsewhere, are what to click next. */
    for (u32 i = 0; i < BLINK_MAX_EFFECTS; ++i) {
        blink_draw_effect(renderer, &view->effects[i]);
    }
    /*
     * As the last step left them, not blended toward the next by alpha: at 60
     * steps per second an edge moves about a pixel a step at most. In spawn
     * order: the one a click takes is on top.
     */
    for (u32 i = 0; i < state->target_count; ++i) {
        blink_draw_target(state, &state->targets[i], renderer);
    }
    rb_renderer_set_camera(renderer, NULL);
}

/* ============================================================================
 * HUD
 *
 * Window pixels, anchored to the window's edges and center (blink_hud_layout).
 * Every size below is in pixels of the builtin font, times the HUD's unit:
 * whole numbers times a whole number, from whole-pixel anchors, so the text
 * stays sharp.
 * ========================================================================== */

#define BLINK_TEXT       8.0f /* a line: the builtin font's own height */
#define BLINK_TITLE_TEXT 16.0f
#define BLINK_PIP_SIDE   7.0f /* as tall as the capitals beside it */
#define BLINK_PIP_STEP   10.0f
#define BLINK_LOGO_CELL  4.0f /* a square of 3 and a gap of 1 */

typedef struct blink_hud {
    rb_renderer   *renderer;
    const rb_font *font;
    rb_ui_layout   layout;
    rb_arena      *frame; /* where a text is composed: drawn, it is done with */
} blink_hud;

/* Text at `size` font pixels in `color`, anchored at `at` in window pixels. */
static void blink_hud_print(const blink_hud *hud, rb_vec2 at, f32 size, rb_text_align_x align_x,
                            rb_text_align_y align_y, rb_color color, rb_string text) {
    rb_text_style style = {.font = hud->font,
                           .size = size * hud->layout.unit,
                           .color = color,
                           .align_x = align_x,
                           .align_y = align_y};
    rb_text_draw(hud->renderer, at.x, at.y, &style, text);
}

/* `x`, `y` HUD units from the window's middle, in window pixels. */
static rb_vec2 blink_hud_at(const blink_hud *hud, f32 x, f32 y) {
    return (rb_vec2){hud->layout.center.x + x * hud->layout.unit,
                     hud->layout.center.y + y * hud->layout.unit};
}

/* A line centered `dy` HUD units below the window's middle. */
static void blink_hud_line(const blink_hud *hud, f32 dy, f32 size, rb_color color, rb_string text) {
    blink_hud_print(hud, blink_hud_at(hud, 0.0f, dy), size, RB_TEXT_ALIGN_CENTER,
                    RB_TEXT_ALIGN_MIDDLE, color, text);
}

/* The logo's letters, 5x5 cells each: a square per '#'. */
#define BLINK_LOGO_LETTERS 5u
static const char BLINK_LOGO[BLINK_LOGO_LETTERS][5][6] = {
    {"####.", "#...#", "####.", "#...#", "####."}, /* B */
    {"#....", "#....", "#....", "#....", "#####"}, /* L */
    {"#####", "..#..", "..#..", "..#..", "#####"}, /* I */
    {"#...#", "##..#", "#.#.#", "#..##", "#...#"}, /* N */
    {"#...#", "#..#.", "###..", "#..#.", "#...#"}, /* K */
};

/* "BLINK" made of squares, centered on `center`, each letter in one of the squares' colors. */
static void blink_draw_logo(const blink_hud *hud, rb_vec2 center) {
    const f32 cell = BLINK_LOGO_CELL * hud->layout.unit;
    /* 5 cells per letter and one between letters: 29 cells, 116 font pixels. */
    const f32 width = (f32)(BLINK_LOGO_LETTERS * 6 - 1) * cell;
    const f32 left = center.x - width * 0.5f;
    const f32 top = center.y - 2.5f * cell;
    for (u32 letter = 0; letter < BLINK_LOGO_LETTERS; ++letter) {
        rb_color color = blink_square_color(letter, 1.0f);
        for (u32 row = 0; row < 5; ++row) {
            for (u32 col = 0; col < 5; ++col) {
                if (BLINK_LOGO[letter][row][col] == '#') {
                    rb_renderer_draw_quad(hud->renderer, left + (f32)(letter * 6 + col) * cell,
                                          top + (f32)row * cell, cell - hud->layout.unit,
                                          cell - hud->layout.unit, color);
                }
            }
        }
    }
}

/*
 * The legend: every kind as it looks in play, at its own size against the
 * others, animated, beside its name and what it does. Kept short to fit a 4:3
 * window: 9 letters for a name, 16 for what it does. Solid squares first (to
 * click), frames, the bonuses, the trap (not to click).
 */
typedef struct blink_legend_entry {
    blink_kind kind;
    u32        color; /* the palette's, for the squares: the bonuses have their own */
    rb_string  name;
    rb_string  does; /* the gold's after its points, the tuning's */
} blink_legend_entry;

static const blink_legend_entry BLINK_LEGEND[] = {
    /* The square in the palette's orange, as on the icon. */
    {BLINK_KIND_CHAIN, 1, RB_STRING("SQUARE"), RB_STRING("MISSED: -1 LIFE")},
    {BLINK_KIND_WAVE, 3, RB_STRING("WAVE"), RB_STRING("ALL OR -1 LIFE")},
    {BLINK_KIND_SWARM, 4, RB_STRING("SWARM"), RB_STRING("MISSED: NO COMBO")},
    {BLINK_KIND_GOLD, 0, RB_STRING("GOLD"), RB_STRING("POINTS")},
    {BLINK_KIND_HEART, 0, RB_STRING("HEART"), RB_STRING("+1 LIFE")},
    {BLINK_KIND_BOMB, 0, RB_STRING("BOMB"), RB_STRING("HITS ALL NEAR IT")},
    {BLINK_KIND_CLEAR, 0, RB_STRING("CLEAR"), RB_STRING("HITS EVERYTHING")},
    {BLINK_KIND_HOURGLASS, 0, RB_STRING("HOURGLASS"), RB_STRING("SLOWS THE TIME")},
    {BLINK_KIND_TRAP, 0, RB_STRING("TRAP"), RB_STRING("CLICKED: -1 LIFE")},
};

/*
 * In HUD units from the window's center: a row per kind, the icon, the name,
 * what it does. The icons through a camera of 7 HUD units per world unit,
 * about a third of the field's 20: the largest square fits its row, the glows
 * of two bonuses one above the other overlap a little. Nine rows end above
 * BACK.
 */
#define BLINK_LEGEND_TOP   (-54.0f)
#define BLINK_LEGEND_ROW   13.0f
#define BLINK_LEGEND_ICON  (-108.0f)
#define BLINK_LEGEND_NAME  (-96.0f)
#define BLINK_LEGEND_DOES  (-16.0f)
#define BLINK_LEGEND_SCALE 7.0f
/* Seconds the icons' animations run before they start over: a bomb's fuse speeds up over them. */
#define BLINK_LEGEND_LOOP 6.0f

/*
 * The camera the title's icons are drawn through: its world is the window, a
 * unit every BLINK_LEGEND_SCALE HUD units from its top left corner.
 */
static rb_camera2d blink_icon_camera(const blink_hud *hud) {
    const f32 per_unit = BLINK_LEGEND_SCALE * hud->layout.unit;
    rb_vec2   size = {hud->layout.window.x / per_unit, hud->layout.window.y / per_unit};
    return rb_camera2d_make(rb_vec2_scale(size, 0.5f), size);
}

/*
 * A kind as in play, at its size, centered `x`, `y` HUD units from the
 * window's center, through blink_icon_camera; looping its animations.
 */
static void blink_draw_icon_look(const blink_state *state, const blink_hud *hud, blink_kind kind,
                                 u32 color, f32 x, f32 y) {
    const f32 per_unit = BLINK_LEGEND_SCALE * hud->layout.unit;
    rb_vec2   at = blink_hud_at(hud, x, y);
    rb_vec2   center = {at.x / per_unit, at.y / per_unit};
    f32       side = state->tuning.kinds[kind].side;
    blink_draw_look(hud->renderer, &(blink_look){.kind = kind,
                                                 .color = color,
                                                 .rect = {center.x - side * 0.5f,
                                                          center.y - side * 0.5f, side, side},
                                                 .age = fmodf(state->phase_time, BLINK_LEGEND_LOOP),
                                                 .lifetime = BLINK_LEGEND_LOOP,
                                                 .alpha = 1.0f,
                                                 .blast_radius = side * 0.8f});
}

static void blink_draw_legend(const blink_state *state, const blink_hud *hud) {
    rb_camera2d icons = blink_icon_camera(hud);
    rb_renderer_set_camera(hud->renderer, &icons);
    for (u32 i = 0; i < RB_ARRAY_COUNT(BLINK_LEGEND); ++i) {
        const blink_legend_entry *entry = &BLINK_LEGEND[i];
        blink_draw_icon_look(state, hud, entry->kind, entry->color, BLINK_LEGEND_ICON,
                             BLINK_LEGEND_TOP + BLINK_LEGEND_ROW * (f32)i);
    }
    rb_renderer_set_camera(hud->renderer, NULL);
    for (u32 i = 0; i < RB_ARRAY_COUNT(BLINK_LEGEND); ++i) {
        f32       y = BLINK_LEGEND_TOP + BLINK_LEGEND_ROW * (f32)i;
        rb_string does = BLINK_LEGEND[i].does;
        if (BLINK_LEGEND[i].kind == BLINK_KIND_GOLD) {
            does =
                rb_string_format(hud->frame, "%u " RB_STRING_FMT,
                                 state->tuning.kinds[BLINK_KIND_GOLD].points, RB_STRING_ARG(does));
        }
        blink_hud_print(hud, blink_hud_at(hud, BLINK_LEGEND_NAME, y), BLINK_TEXT,
                        RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_MIDDLE, blink_white(1.0f),
                        BLINK_LEGEND[i].name);
        blink_hud_print(hud, blink_hud_at(hud, BLINK_LEGEND_DOES, y), BLINK_TEXT,
                        RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_MIDDLE, blink_white(0.6f), does);
    }
}

/*
 * Who made what Blink plays with: the sounds' authors, as in
 * assets/CREDITS.md (kept in step with it by hand), the font, the engine.
 * Headings white, names softer; none leaves a line empty.
 */
typedef struct blink_credit {
    rb_string text;
    bool      heading;
} blink_credit;

static const blink_credit BLINK_CREDITS[] = {
    {RB_STRING("SOUNDS: CC0, FROM FREESOUND"), true},
    {RB_STRING_NONE, false},
    {RB_STRING("kianda, LilMati, Splashdust,"), false},
    {RB_STRING("Unicornaphobist, noirenex,"), false},
    {RB_STRING("lulyc, thehorriblejoke,"), false},
    {RB_STRING("KevinVG207, Qvantor, xkeril"), false},
    {RB_STRING_NONE, false},
    {RB_STRING("FONT: DRAWN FOR REBORN ENGINE"), true},
    {RB_STRING_NONE, false},
    {RB_STRING("MADE WITH REBORN ENGINE"), true},
};

static void blink_draw_credits(const blink_hud *hud) {
    for (u32 i = 0; i < RB_ARRAY_COUNT(BLINK_CREDITS); ++i) {
        const blink_credit *line = &BLINK_CREDITS[i];
        if (line->text.data != NULL) {
            blink_hud_line(hud, -44.0f + 10.0f * (f32)i, BLINK_TEXT,
                           blink_white(line->heading ? 1.0f : 0.6f), line->text);
        }
    }
}

/* The coins wear the gold diamond's color, as a purchase rings its coin. */
static rb_color blink_coin_color(f32 alpha) {
    return blink_kind_color(BLINK_KIND_GOLD, 0, alpha);
}

/*
 * The shop: what each item looks like in play (a heart for the lives' room),
 * its name and what it does; the buttons, on the same rows, come from the input
 * layer. An item locked says which one it waits for.
 */
typedef struct blink_shop_entry {
    blink_kind look;
    rb_string  name;
    rb_string  does;
} blink_shop_entry;

static const blink_shop_entry BLINK_SHOP[BLINK_ITEM_COUNT] = {
    [BLINK_ITEM_LIFE] = {BLINK_KIND_HEART, RB_STRING("EXTRA LIFE"), RB_STRING("ROOM FOR A LIFE")},
    [BLINK_ITEM_HOURGLASS] = {BLINK_KIND_HOURGLASS, RB_STRING("HOURGLASS"),
                              RB_STRING("SLOWS THE TIME")},
    [BLINK_ITEM_LIFE_2] = {BLINK_KIND_HEART, RB_STRING("EXTRA LIFE"),
                           RB_STRING("ROOM FOR ANOTHER")},
};

/* HUD units from the center: the icons, then the names and uses left-aligned. */
#define BLINK_SHOP_ICON (-104.0f)
#define BLINK_SHOP_TEXT (-92.0f)

static void blink_draw_shop(const blink_state *state, const blink_hud *hud) {
    rb_string line = rb_string_format(hud->frame, "COINS %u", state->progress.coins);
    blink_hud_line(hud, -56.0f, BLINK_TEXT, blink_coin_color(1.0f), line);
    rb_camera2d icons = blink_icon_camera(hud);
    rb_renderer_set_camera(hud->renderer, &icons);
    for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
        f32 row = blink_shop_row((blink_item)item);
        blink_draw_icon_look(state, hud, BLINK_SHOP[item].look, 0, BLINK_SHOP_ICON, row);
    }
    rb_renderer_set_camera(hud->renderer, NULL);
    for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
        const blink_shop_entry *entry = &BLINK_SHOP[item];
        f32                     row = blink_shop_row((blink_item)item);
        bool locked = blink_get_item_status(state, (blink_item)item) == BLINK_ITEM_STATUS_LOCKED;
        rb_string after = rb_string_format(
            hud->frame, "AFTER " RB_STRING_FMT,
            RB_STRING_ARG(BLINK_SHOP[state->tuning.items[item].prerequisite].name));
        blink_hud_print(hud, blink_hud_at(hud, BLINK_SHOP_TEXT, row - 6.0f), BLINK_TEXT,
                        RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_MIDDLE, blink_white(locked ? 0.4f : 1.0f),
                        entry->name);
        blink_hud_print(hud, blink_hud_at(hud, BLINK_SHOP_TEXT, row + 6.0f), BLINK_TEXT,
                        RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_MIDDLE, blink_white(locked ? 0.3f : 0.6f),
                        locked ? after : entry->does);
    }
}

/*
 * The title's page: the logo over the menu's buttons, or the shop, the legend
 * or the credits under their heading. The buttons themselves, BACK too, are
 * drawn with every phase's (blink_draw_buttons).
 */
static void blink_draw_title(const blink_state *state, const blink_hud *hud) {
    switch (state->page) {
    case BLINK_PAGE_MENU: {
        blink_draw_logo(hud, blink_hud_at(hud, 0.0f, -58.0f));
        blink_hud_line(hud, -36.0f, BLINK_TEXT, blink_white(0.6f), RB_STRING("CLICK THE SQUARES"));
        /*
         * Under the buttons, once there are any: the record the next game
         * plays against, the coins the shop takes.
         */
        rb_string line;
        if (state->progress.best > 0) {
            line = rb_string_format(hud->frame, "BEST %u", state->progress.best);
            blink_hud_line(hud, 62.0f, BLINK_TEXT, blink_white(0.6f), line);
        }
        if (state->progress.coins > 0) {
            line = rb_string_format(hud->frame, "COINS %u", state->progress.coins);
            blink_hud_line(hud, 74.0f, BLINK_TEXT, blink_coin_color(0.8f), line);
        }
        break;
    }
    case BLINK_PAGE_SHOP:
        blink_hud_line(hud, -74.0f, BLINK_TITLE_TEXT, blink_white(1.0f), RB_STRING("SHOP"));
        blink_draw_shop(state, hud);
        break;
    case BLINK_PAGE_LEGEND:
        blink_hud_line(hud, -74.0f, BLINK_TITLE_TEXT, blink_white(1.0f), RB_STRING("LEGEND"));
        blink_draw_legend(state, hud);
        break;
    case BLINK_PAGE_CREDITS:
        blink_hud_line(hud, -70.0f, BLINK_TITLE_TEXT, blink_white(1.0f), RB_STRING("CREDITS"));
        blink_draw_credits(hud);
        break;
    }
}

/* The pause button's two bars, in its middle: as tall as a capital, a gap of two between. */
static void blink_draw_pause_icon(const blink_hud *hud, rb_rect r, rb_color color) {
    f32 u = hud->layout.unit;
    f32 top = r.y + (r.height - 7.0f * u) * 0.5f;
    f32 left = r.x + (r.width - 6.0f * u) * 0.5f;
    rb_renderer_draw_quad(hud->renderer, left, top, 2.0f * u, 7.0f * u, color);
    rb_renderer_draw_quad(hud->renderer, left + 4.0f * u, top, 2.0f * u, 7.0f * u, color);
}

/*
 * The buttons the state shows, from the input layer's own list: drawn where
 * a press is tested. A dark face and a frame, brighter under the mouse, light
 * with dark ink while held; a disabled one fades.
 */
static void blink_draw_buttons(const blink_state *state, const blink_hud *hud, const rb_ui *ui) {
    blink_buttons buttons;
    blink_input_buttons(state, hud->layout.window, hud->frame, &buttons);
    const f32 u = hud->layout.unit;
    for (u32 i = 0; i < buttons.list.count; ++i) {
        const rb_ui_widget *button = &buttons.list.items[i];
        rb_rect             r = button->rect;
        rb_ui_state         stands = rb_ui_get_state(ui, &buttons.list, button);
        bool                held = stands == RB_UI_STATE_HELD;
        bool                hover = stands == RB_UI_STATE_HOVERED;
        rb_renderer_draw_sprite(
            hud->renderer,
            &(rb_sprite){.rect = r,
                         .color = held    ? rb_color_srgb(0.75f, 0.78f, 0.85f, 0.95f)
                                  : hover ? rb_color_srgb(0.22f, 0.24f, 0.32f, 0.95f)
                                          : rb_color_srgb(0.10f, 0.11f, 0.15f, 0.90f),
                         .border_width = u,
                         .border_color = blink_white(held || hover ? 1.0f : 0.45f)});
        rb_color ink = held ? rb_color_srgb(0.10f, 0.11f, 0.15f, 1.0f)
                            : blink_white(hover                            ? 1.0f
                                          : stands == RB_UI_STATE_DISABLED ? 0.35f
                                                                           : 0.85f);
        if (button->label.length == 0) {
            blink_draw_pause_icon(hud, r, ink);
        } else {
            blink_hud_print(hud, rb_rect_center(r), BLINK_TEXT, RB_TEXT_ALIGN_CENTER,
                            RB_TEXT_ALIGN_MIDDLE, ink, button->label);
        }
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
        rb_vec2   world = {area.x + area.width * 0.5f, area.y - rise - (combo ? 0.6f : 0.0f)};
        rb_string text = rb_string_format(hud->frame, combo ? "x%u" : "+%u", effect->value);
        f32       size = combo ? BLINK_TITLE_TEXT : BLINK_TEXT;
        /* Inside the window, at whole pixels: a target on the edge keeps its text in sight. */
        rb_vec2 extent = rb_text_measure(
            &(rb_text_style){.font = hud->font, .size = size * hud->layout.unit}, text);
        rb_vec2 at = rb_camera2d_world_to_screen(camera, hud->layout.window, world);
        at.x = floorf(rb_clamp(at.x, extent.x * 0.5f, hud->layout.window.x - extent.x * 0.5f));
        at.y = floorf(rb_clamp(at.y, extent.y, hud->layout.window.y));
        rb_color color =
            combo ? blink_combo_color(alpha) : blink_kind_color(effect->kind, effect->color, alpha);
        blink_hud_print(hud, at, size, RB_TEXT_ALIGN_CENTER, RB_TEXT_ALIGN_BOTTOM, color, text);
    }
}

/*
 * The score and the multiplier (from x2) in the top left corner, the level in
 * the middle, a pip per life in the top right one: room for the most a game
 * holds (blink_max_lives), the ones not held faded.
 */
static void blink_draw_status(const blink_state *state, const blink_hud *hud) {
    f32       u = hud->layout.unit;
    f32       margin = BLINK_HUD_MARGIN * u;
    rb_string line = rb_string_format(hud->frame, "SCORE %u", state->score);
    blink_hud_print(hud, (rb_vec2){margin, margin}, BLINK_TEXT, RB_TEXT_ALIGN_LEFT,
                    RB_TEXT_ALIGN_TOP, blink_white(1.0f), line);
    u32 multiplier = blink_multiplier(state);
    if (multiplier > 1) {
        line = rb_string_format(hud->frame, "x%u", multiplier);
        blink_hud_print(hud, (rb_vec2){margin, margin + 2.0f * BLINK_TEXT * u}, BLINK_TEXT,
                        RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP, blink_combo_color(1.0f), line);
    }
    line = rb_string_format(hud->frame, "LEVEL %u", state->level);
    blink_hud_print(hud, (rb_vec2){hud->layout.center.x, margin}, BLINK_TEXT, RB_TEXT_ALIGN_CENTER,
                    RB_TEXT_ALIGN_TOP, blink_white(0.6f), line);

    /* n pips and the n - 1 gaps between them, ending a margin left of the pause button. */
    u32 lives = blink_max_lives(state);
    f32 row = (f32)lives * BLINK_PIP_STEP - (BLINK_PIP_STEP - BLINK_PIP_SIDE);
    f32 left = hud->layout.window.x - margin - (BLINK_PAUSE_SIDE + BLINK_HUD_MARGIN + row) * u;
    for (u32 i = 0; i < lives; ++i) {
        rb_color color =
            i < state->lives ? rb_color_srgb(0.95f, 0.95f, 0.95f, 1.0f) : blink_white(0.15f);
        rb_renderer_draw_quad(hud->renderer, left + (f32)i * BLINK_PIP_STEP * u, margin,
                              BLINK_PIP_SIDE * u, BLINK_PIP_SIDE * u, color);
    }
}

/*
 * Over the dark red field: the final score, NEW BEST in the multiplier's
 * yellow when it beat the best one, the coins it earned in gold, and, once a
 * click may restart, how to (MENU under it, a button).
 */
static void blink_draw_game_over(const blink_state *state, const blink_hud *hud) {
    rb_string summary =
        rb_string_format(hud->frame, "SCORE %u  BEST %u", state->score, state->progress.best);
    blink_hud_line(hud, -20.0f, BLINK_TITLE_TEXT, blink_white(1.0f), RB_STRING("GAME OVER"));
    blink_hud_line(hud, 0.0f, BLINK_TEXT, blink_white(1.0f), summary);
    if (state->new_best) {
        blink_hud_line(hud, 12.0f, BLINK_TEXT, blink_combo_color(1.0f), RB_STRING("NEW BEST"));
    }
    /* A practice game earns none: no line rather than "+0". */
    if (state->earned > 0) {
        summary = rb_string_format(hud->frame, "+%u COINS", state->earned);
        blink_hud_line(hud, 24.0f, BLINK_TEXT, blink_coin_color(1.0f), summary);
    }
    if (blink_has_restart_delay_passed(state)) {
        blink_hud_line(hud, 40.0f, BLINK_TEXT, blink_white(0.6f), RB_STRING("CLICK OR SPACE"));
    }
}

/* Before a game's first square: where to look, and that it is about to start. */
static void blink_draw_ready(const blink_hud *hud) {
    blink_hud_line(hud, 0.0f, BLINK_TITLE_TEXT, blink_white(1.0f), RB_STRING("READY"));
}

/* Between two levels, over the empty field: the one about to begin. */
static void blink_draw_level(const blink_state *state, const blink_hud *hud) {
    rb_string line = rb_string_format(hud->frame, "LEVEL %u", state->level);
    blink_hud_line(hud, 0.0f, BLINK_TITLE_TEXT, blink_white(1.0f), line);
}

/* Paused: PAUSED over the empty field and RESUME under it; after a resume, READY. */
static void blink_draw_paused(const blink_state *state, const blink_hud *hud) {
    if (!blink_is_resumable(state)) {
        blink_draw_ready(hud);
        return;
    }
    blink_hud_line(hud, -16.0f, BLINK_TITLE_TEXT, blink_white(1.0f), RB_STRING("PAUSED"));
}

void blink_view_draw(const blink_view *view, const blink_state *state, const rb_camera2d *camera,
                     const rb_font *font, rb_vec2 target, const rb_ui *ui, rb_arena *frame,
                     rb_renderer *renderer) {
    RB_ASSERT(view != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(camera != NULL);
    RB_ASSERT(font != NULL);
    RB_ASSERT(ui != NULL);
    RB_ASSERT(frame != NULL);
    blink_draw_field(view, state, camera, renderer);

    const blink_hud hud = {
        .renderer = renderer, .font = font, .layout = blink_hud_layout(target), .frame = frame};
    switch (state->phase) {
    case BLINK_PHASE_TITLE:
        blink_draw_title(state, &hud);
        break;
    case BLINK_PHASE_READY:
    case BLINK_PHASE_PLAYING:
    case BLINK_PHASE_LEVEL:
        blink_draw_status(state, &hud);
        if (state->paused) {
            blink_draw_paused(state, &hud);
        } else if (state->phase == BLINK_PHASE_READY) {
            blink_draw_ready(&hud);
        } else if (state->phase == BLINK_PHASE_LEVEL) {
            blink_draw_level(state, &hud);
        }
        break;
    case BLINK_PHASE_GAME_OVER:
        blink_draw_game_over(state, &hud);
        break;
    }
    if (!state->paused) {
        blink_draw_popups(view, camera, &hud);
    }
    blink_draw_buttons(state, &hud, ui);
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
