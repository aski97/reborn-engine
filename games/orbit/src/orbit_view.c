/* Orbit's presentation layer (ADR 0014, ADR 0030). */
#include "orbit_view.h"

#include <stdio.h>

#include <reborn/assert.h>
#include <reborn/color.h>
#include <reborn/log.h>
#include <reborn/text.h>

#define ORBIT_RADIANS_TO_DEGREES (180.0f / RB_PI)

/* The arc's width outward from the ring, world units: the ball bounces off its inner edge. */
#define ORBIT_ARC_THICKNESS 0.22f

static rb_color orbit_arc_color(f32 flash) {
    /* Blue, toward white as a bounce flashes it. */
    return rb_color_srgb(0.30f + 0.70f * flash, 0.78f + 0.22f * flash, 1.0f, 1.0f);
}

static rb_color orbit_ball_color(f32 alpha) {
    return rb_color_srgb(1.0f, 0.85f, 0.30f, alpha);
}

/* ============================================================================
 * Effects (world units): what answers a bounce or a lost ball
 * ========================================================================== */

#define ORBIT_SPARK_TIME     0.35f /* seconds */
#define ORBIT_BURST_TIME     0.60f
#define ORBIT_ARC_FLASH_TIME 0.15f

static f32 orbit_effect_duration(orbit_effect_type type) {
    switch (type) {
    case ORBIT_EFFECT_SPARK:
        return ORBIT_SPARK_TIME;
    case ORBIT_EFFECT_BURST:
        return ORBIT_BURST_TIME;
    case ORBIT_EFFECT_NONE:
        break;
    }
    return 0.0f;
}

/* A free slot, or else the effect nearest its end: the newest is what just happened. */
static void orbit_effect_start(orbit_view *view, orbit_effect effect) {
    orbit_effect *slot = &view->effects[0];
    f32           slot_done = 0.0f;
    for (u32 i = 0; i < ORBIT_MAX_EFFECTS; ++i) {
        orbit_effect *candidate = &view->effects[i];
        if (candidate->type == ORBIT_EFFECT_NONE) {
            slot = candidate;
            break;
        }
        f32 done = candidate->age / orbit_effect_duration(candidate->type);
        if (done > slot_done) {
            slot = candidate;
            slot_done = done;
        }
    }
    *slot = effect;
}

/* Where the ball touched the ring: its center at the contact, pushed out by its radius. */
static rb_vec2 orbit_touch_point(const orbit_state *state, const orbit_event *event) {
    return rb_vec2_add(event->point,
                       rb_vec2_scale(rb_vec2_from_angle(event->angle), state->tuning.ball_radius));
}

static void orbit_draw_effect(rb_renderer *renderer, const orbit_effect *effect) {
    /* 0 as it starts, toward 1 as it ends. */
    f32 t = effect->age / orbit_effect_duration(effect->type);
    f32 fade = 1.0f - t;
    switch (effect->type) {
    case ORBIT_EFFECT_SPARK:
        rb_renderer_draw_circle(
            renderer, &(rb_circle){.center = effect->point,
                                   .radius = 0.12f + 0.40f * t,
                                   .thickness = 0.05f,
                                   .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.8f * fade)});
        break;
    case ORBIT_EFFECT_BURST:
        rb_renderer_draw_circle(
            renderer, &(rb_circle){.center = effect->point,
                                   .radius = 0.30f * fade,
                                   .color = rb_color_srgb(0.95f, 0.25f, 0.20f, 0.5f * fade)});
        rb_renderer_draw_circle(renderer,
                                &(rb_circle){.center = effect->point,
                                             .radius = 0.20f + 0.80f * t,
                                             .thickness = 0.07f,
                                             .color = rb_color_srgb(0.95f, 0.25f, 0.20f, fade)});
        break;
    case ORBIT_EFFECT_NONE:
        break;
    }
}

orbit_pose orbit_view_blend(const orbit_state *previous, const orbit_state *current, f32 alpha) {
    RB_ASSERT(previous != NULL);
    RB_ASSERT(current != NULL);
    /* The shorter turn: from 3.10 to -3.10 is 0.08 clockwise, not 6.2 back through 0. */
    f32 turn = rb_angle_wrap(current->arc_angle - previous->arc_angle);
    return (orbit_pose){
        .ball = rb_vec2_lerp(previous->ball, current->ball, alpha),
        .arc_angle = rb_angle_wrap(previous->arc_angle + turn * alpha),
        .ring_radius = rb_lerp(previous->ring_radius, current->ring_radius, alpha),
    };
}

void orbit_view_update(orbit_view *view, const orbit_state *state, const orbit_events *events,
                       f32 dt) {
    RB_ASSERT(view != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(events != NULL);
    /* Paused, the effects hold where they are, like everything else. */
    f32 age = state->paused ? 0.0f : dt;
    for (u32 i = 0; i < ORBIT_MAX_EFFECTS; ++i) {
        orbit_effect *effect = &view->effects[i];
        if (effect->type == ORBIT_EFFECT_NONE) {
            continue;
        }
        effect->age += age;
        if (effect->age >= orbit_effect_duration(effect->type)) {
            *effect = (orbit_effect){0};
        }
    }
    view->arc_flash = view->arc_flash > age ? view->arc_flash - age : 0.0f;

    /* In the order they happened within the step: the actions first, then the time. */
    for (u32 i = 0; i < events->count; ++i) {
        const orbit_event *event = &events->items[i];
        switch (event->type) {
        case ORBIT_EVENT_STARTED:
            RB_LOG_INFO("New game: %u lives", state->lives);
            break;
        case ORBIT_EVENT_READY:
            RB_LOG_DEBUG("Ready: the ball waits at the center");
            break;
        case ORBIT_EVENT_LAUNCHED:
            RB_LOG_DEBUG("Launched at %.0f degrees, speed %.2f",
                         (double)(event->angle * ORBIT_RADIANS_TO_DEGREES), (double)event->speed);
            break;
        case ORBIT_EVENT_BOUNCED:
            RB_LOG_INFO("Bounce: score %u, speed %.2f, ring %.2f (hit at %+.2f of the arc)",
                        state->score, (double)event->speed, (double)state->ring_radius,
                        (double)event->offset);
            orbit_effect_start(view, (orbit_effect){.type = ORBIT_EFFECT_SPARK,
                                                    .point = orbit_touch_point(state, event)});
            view->arc_flash = ORBIT_ARC_FLASH_TIME;
            break;
        case ORBIT_EVENT_MISSED:
            RB_LOG_INFO("Missed by %.1f degrees: %u %s left",
                        (double)(event->offset * ORBIT_RADIANS_TO_DEGREES), state->lives,
                        state->lives == 1 ? "life" : "lives");
            orbit_effect_start(view, (orbit_effect){.type = ORBIT_EFFECT_BURST,
                                                    .point = orbit_touch_point(state, event)});
            break;
        case ORBIT_EVENT_GAME_OVER:
            RB_LOG_INFO("Game over: score %u, best %u. Space or click to play again", state->score,
                        state->best);
            break;
        case ORBIT_EVENT_PAUSED:
            RB_LOG_INFO("Paused: P or Escape to resume");
            break;
        case ORBIT_EVENT_RESUMED:
            RB_LOG_INFO("Resumed");
            break;
        }
    }
}

/* ============================================================================
 * Field
 * ========================================================================== */

/* The world, through the camera: the field, the track, the arc, the effects, the ball. */
static void orbit_draw_field(const orbit_view *view, const orbit_state *state, orbit_pose pose,
                             const rb_camera2d *camera, rb_renderer *renderer) {
    rb_renderer_set_camera(renderer, camera);
    bool over = state->phase == ORBIT_PHASE_GAME_OVER;
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, state->tuning.field.x, state->tuning.field.y,
                          over ? rb_color_srgb(0.25f, 0.05f, 0.06f, 1.0f)
                               : rb_color_srgb(0.07f, 0.08f, 0.11f, 1.0f));

    /*
     * The arc and its track lie outside the ring's radius, so the ball's edge
     * meets the arc's inner edge exactly where the rules bounce it.
     */
    f32 outer = pose.ring_radius + ORBIT_ARC_THICKNESS;
    rb_renderer_draw_circle(renderer,
                            &(rb_circle){.center = state->center,
                                         .radius = outer,
                                         .thickness = ORBIT_ARC_THICKNESS,
                                         .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.07f)});
    rb_renderer_draw_circle(renderer,
                            &(rb_circle){.center = state->center,
                                         .radius = pose.ring_radius + 0.015f,
                                         .thickness = 0.03f,
                                         .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.25f)});
    rb_renderer_draw_circle(
        renderer, &(rb_circle){.center = state->center,
                               .radius = outer,
                               .thickness = ORBIT_ARC_THICKNESS,
                               .rotation = pose.arc_angle,
                               .sweep = state->tuning.arc_sweep,
                               .color = orbit_arc_color(view->arc_flash / ORBIT_ARC_FLASH_TIME)});

    for (u32 i = 0; i < ORBIT_MAX_EFFECTS; ++i) {
        orbit_draw_effect(renderer, &view->effects[i]);
    }
    /* On the title the text sits where the ball would; after the game over the ball is gone. */
    if (state->phase != ORBIT_PHASE_TITLE && !over) {
        rb_renderer_draw_circle(renderer, &(rb_circle){.center = pose.ball,
                                                       .radius = state->tuning.ball_radius,
                                                       .color = orbit_ball_color(1.0f)});
    }
    if (state->paused) {
        rb_renderer_draw_quad(renderer, 0.0f, 0.0f, state->tuning.field.x, state->tuning.field.y,
                              rb_color_srgb(0.0f, 0.0f, 0.0f, 0.55f));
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

#define ORBIT_HUD_DESIGN_HEIGHT 180.0f /* window pixels per unit of scale */
#define ORBIT_HUD_MARGIN        6.0f   /* from the window's edges */
#define ORBIT_TEXT              8.0f   /* a line: the builtin font's own height */
#define ORBIT_BIG_TEXT          16.0f
#define ORBIT_LOGO_TEXT         24.0f
#define ORBIT_PIP_SIDE          7.0f /* as tall as the capitals beside it */
#define ORBIT_PIP_STEP          10.0f
#define ORBIT_PROMPT_PERIOD     1.0f /* seconds: "PRESS SPACE" shows for the first half */

f32 orbit_view_hud_scale(f32 pixel_height) {
    if (pixel_height < 2.0f * ORBIT_HUD_DESIGN_HEIGHT) {
        return 1.0f;
    }
    /* The cast drops the fraction: a scale of 3.9 would make the font's pixels uneven. */
    return (f32)(u32)(pixel_height / ORBIT_HUD_DESIGN_HEIGHT);
}

typedef struct orbit_hud {
    rb_renderer   *renderer;
    const rb_font *font;
    f32            unit;   /* window pixels per font pixel */
    rb_vec2        size;   /* the window, in pixels */
    rb_vec2        center; /* rounded down to a whole pixel: the ring's center on screen */
} orbit_hud;

/*
 * White text, `size` font pixels high and faded by `alpha`, centered `dy`
 * font pixels below the window's middle.
 */
static void orbit_hud_line(const orbit_hud *hud, f32 dy, f32 size, f32 alpha, const char *text) {
    rb_text_style style = {.font = hud->font,
                           .size = size * hud->unit,
                           .color = rb_color_srgb(1.0f, 1.0f, 1.0f, alpha),
                           .align_x = RB_TEXT_CENTER,
                           .align_y = RB_TEXT_MIDDLE};
    rb_text_draw(hud->renderer, hud->center.x, hud->center.y + dy * hud->unit, &style, text);
}

/* The rules' clock, not the wall clock: a replay blinks the same way. */
static bool orbit_prompt_on(const orbit_state *state) {
    f32 cycle = state->phase_time / ORBIT_PROMPT_PERIOD;
    return cycle - (f32)(u32)cycle < 0.5f;
}

/* Inside the ring, which the field draws around it: its arc turns already, to try the keys. */
static void orbit_draw_title(const orbit_state *state, const orbit_hud *hud) {
    orbit_hud_line(hud, -22.0f, ORBIT_LOGO_TEXT, 1.0f, "ORBIT");
    orbit_hud_line(hud, 4.0f, ORBIT_TEXT, 0.6f, "KEEP THE BALL IN");
    orbit_hud_line(hud, 16.0f, ORBIT_TEXT, 0.6f, "ARROWS OR MOUSE");
    if (orbit_prompt_on(state)) {
        orbit_hud_line(hud, 34.0f, ORBIT_TEXT, 1.0f, "PRESS SPACE");
    }
}

/* The score in the top left corner, a pip per life in the top right one (faded once lost). */
static void orbit_draw_status(const orbit_state *state, const orbit_hud *hud) {
    f32  u = hud->unit;
    f32  margin = ORBIT_HUD_MARGIN * u;
    char score[32];
    snprintf(score, sizeof(score), "SCORE %u", state->score);
    rb_text_style style = {.font = hud->font,
                           .size = ORBIT_TEXT * u,
                           .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f),
                           .align_x = RB_TEXT_LEFT,
                           .align_y = RB_TEXT_TOP};
    rb_text_draw(hud->renderer, margin, margin, &style, score);

    /* n pips and the n - 1 gaps between them, ending at the right margin: round, like the ball. */
    u32 lives = state->tuning.lives;
    f32 row = (f32)lives * ORBIT_PIP_STEP - (ORBIT_PIP_STEP - ORBIT_PIP_SIDE);
    f32 left = hud->size.x - margin - row * u;
    f32 radius = ORBIT_PIP_SIDE * 0.5f * u;
    for (u32 i = 0; i < lives; ++i) {
        rb_color color =
            i < state->lives ? orbit_ball_color(1.0f) : rb_color_srgb(1.0f, 1.0f, 1.0f, 0.15f);
        rb_renderer_draw_circle(
            hud->renderer,
            &(rb_circle){.center = {left + (f32)i * ORBIT_PIP_STEP * u + radius, margin + radius},
                         .radius = radius,
                         .color = color});
    }
}

/* Over the dark red field: the final score and, once a click may restart, how to. */
static void orbit_draw_game_over(const orbit_state *state, const orbit_hud *hud) {
    char summary[64];
    snprintf(summary, sizeof(summary), "SCORE %u  BEST %u", state->score, state->best);
    orbit_hud_line(hud, -14.0f, ORBIT_BIG_TEXT, 1.0f, "GAME OVER");
    orbit_hud_line(hud, 6.0f, ORBIT_TEXT, 1.0f, summary);
    if (state->phase_time >= state->tuning.restart_delay) {
        orbit_hud_line(hud, 22.0f, ORBIT_TEXT, 0.6f, "CLICK OR SPACE");
    }
}

void orbit_view_draw(const orbit_view *view, const orbit_state *previous,
                     const orbit_state *current, f32 alpha, const rb_camera2d *camera,
                     const rb_font *font, rb_vec2 target, rb_renderer *renderer) {
    RB_ASSERT(view != NULL);
    RB_ASSERT(previous != NULL && current != NULL);
    RB_ASSERT(camera != NULL);
    RB_ASSERT(font != NULL);
    orbit_draw_field(view, current, orbit_view_blend(previous, current, alpha), camera, renderer);

    orbit_hud hud = {
        .renderer = renderer,
        .font = font,
        .unit = orbit_view_hud_scale(target.y),
        .size = target,
        .center = {(f32)(u32)(target.x * 0.5f), (f32)(u32)(target.y * 0.5f)},
    };
    switch (current->phase) {
    case ORBIT_PHASE_TITLE:
        orbit_draw_title(current, &hud);
        break;
    case ORBIT_PHASE_READY:
        orbit_draw_status(current, &hud);
        /* Above the ball, which waits at the center. */
        if (!current->paused) {
            orbit_hud_line(&hud, -20.0f, ORBIT_BIG_TEXT, 1.0f, "READY");
        }
        break;
    case ORBIT_PHASE_PLAYING:
    case ORBIT_PHASE_MISSED:
        orbit_draw_status(current, &hud);
        break;
    case ORBIT_PHASE_GAME_OVER:
        orbit_draw_game_over(current, &hud);
        break;
    }
    if (current->paused) {
        /* Where READY stands, above the middle and below it: clear of a ball waiting there. */
        orbit_hud_line(&hud, -20.0f, ORBIT_BIG_TEXT, 1.0f, "PAUSED");
        orbit_hud_line(&hud, 14.0f, ORBIT_TEXT, 0.6f, "P TO RESUME");
    }
}

/* ============================================================================
 * Icon
 * ========================================================================== */

/* Inside the square [lo, hi] x [lo, hi] with corners rounded by `radius`. */
static bool in_rounded_square(f32 x, f32 y, f32 lo, f32 hi, f32 radius) {
    /* The nearest point of the square shrunk by the radius: within it, the distance is 0. */
    f32 cx = x < lo + radius ? lo + radius : x > hi - radius ? hi - radius : x;
    f32 cy = y < lo + radius ? lo + radius : y > hi - radius ? hi - radius : y;
    f32 dx = x - cx;
    f32 dy = y - cy;
    return dx * dx + dy * dy <= radius * radius;
}

/*
 * Each pixel is sampled 4x4 times: the share of samples inside the tile is
 * its alpha, so curves fade instead of stepping, even at 16 pixels. Colors are
 * sRGB bytes, as rb_image wants them.
 */
#define ICON_SAMPLES 4u

/* What covers a sample of the tile, the topmost first: the ball, the arc, the ring, the tile. */
static const u8 *orbit_icon_color(f32 px, f32 py, f32 s) {
    static const u8 tile[3] = {24, 27, 38};
    static const u8 border[3] = {96, 104, 132};
    static const u8 ring[3] = {70, 78, 104};
    static const u8 arc[3] = {77, 199, 255};
    static const u8 ball[3] = {255, 217, 77}; /* the ball's yellow */
    rb_vec2         from_center = {px - s * 0.5f, py - s * 0.5f};
    f32             distance = rb_vec2_length(from_center);
    rb_vec2         ball_offset = {px - s * 0.60f, py - s * 0.58f};
    if (rb_vec2_length(ball_offset) <= s * 0.11f) {
        return ball;
    }
    /* Along the top, 100 degrees wide: the angle from straight up within 50 degrees. */
    f32 from_top = rb_angle_wrap(rb_vec2_angle(from_center) + RB_PI * 0.5f);
    if (distance >= s * 0.27f && distance <= s * 0.39f &&
        fabsf(from_top) <= RB_PI * 50.0f / 180.0f) {
        return arc;
    }
    if (distance >= s * 0.27f && distance <= s * 0.31f) {
        return ring;
    }
    const f32 edge = s / 16.0f; /* the border: 1 pixel at 16, 4 at 64 */
    if (in_rounded_square(px, py, edge, s - edge, s * 0.2f - edge)) {
        return tile;
    }
    return border;
}

void orbit_view_draw_icon(u32 side, u8 *pixels) {
    RB_ASSERT(side > 0 && pixels != NULL);
    const f32 s = (f32)side;
    for (u32 y = 0; y < side; ++y) {
        for (u32 x = 0; x < side; ++x) {
            u32 sum[3] = {0};
            u32 covered = 0;
            for (u32 sy = 0; sy < ICON_SAMPLES; ++sy) {
                for (u32 sx = 0; sx < ICON_SAMPLES; ++sx) {
                    /* The sample's center inside the pixel. */
                    f32 px = (f32)x + ((f32)sx + 0.5f) / (f32)ICON_SAMPLES;
                    f32 py = (f32)y + ((f32)sy + 0.5f) / (f32)ICON_SAMPLES;
                    if (!in_rounded_square(px, py, 0.0f, s, s * 0.2f)) {
                        continue;
                    }
                    const u8 *color = orbit_icon_color(px, py, s);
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
