/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The look of Orbit: its effects and shake, the field, the HUD and the title's pages, the icon. */
#include "orbit_view.h"

#include <reborn/core/assert.h>
#include <reborn/core/color.h>
#include <reborn/core/log.h>
#include <reborn/core/random.h>
#include <reborn/text/text.h>

#include "orbit_input.h"

#define ORBIT_RADIANS_TO_DEGREES (180.0f / RB_PI)

/* The arc's width outward from the ring, world units: the ball bounces off its inner edge. */
#define ORBIT_ARC_THICKNESS 0.22f

/* ============================================================================
 * Colors and names
 * ========================================================================== */

static rb_color orbit_arc_color(f32 flash) {
    /* Blue, toward white as a bounce flashes it. */
    return rb_color_srgb(0.30f + 0.70f * flash, 0.78f + 0.22f * flash, 1.0f, 1.0f);
}

/* The ball's yellow: the lives' pips and the combo wear it too. */
static rb_color orbit_ball_color(f32 alpha) {
    return rb_color_srgb(1.0f, 0.85f, 0.30f, alpha);
}

static rb_color orbit_red(f32 alpha) {
    return rb_color_srgb(0.95f, 0.25f, 0.20f, alpha);
}

/* The field after the game over. */
static rb_color orbit_over_color(f32 alpha) {
    return rb_color_srgb(0.25f, 0.05f, 0.06f, alpha);
}

static rb_color orbit_white(f32 alpha) {
    return rb_color_srgb(1.0f, 1.0f, 1.0f, alpha);
}

static rb_color orbit_kind_color(orbit_pickup_kind kind, f32 alpha) {
    switch (kind) {
    case ORBIT_PICKUP_STAR:
        return rb_color_srgb(1.0f, 0.70f, 0.15f, alpha);
    case ORBIT_PICKUP_WIDE:
        return rb_color_srgb(0.30f, 0.78f, 1.0f, alpha);
    case ORBIT_PICKUP_SLOW:
        return rb_color_srgb(0.75f, 0.55f, 1.0f, alpha);
    case ORBIT_PICKUP_SHIELD:
        return rb_color_srgb(0.40f, 0.95f, 0.50f, alpha);
    case ORBIT_PICKUP_SPLIT:
        return rb_color_srgb(1.0f, 0.45f, 0.65f, alpha);
    case ORBIT_PICKUP_COUNT:
        break;
    }
    return orbit_white(alpha);
}

rb_string orbit_pickup_name(orbit_pickup_kind kind) {
    switch (kind) {
    case ORBIT_PICKUP_STAR:
        return RB_STRING("star");
    case ORBIT_PICKUP_WIDE:
        return RB_STRING("wide");
    case ORBIT_PICKUP_SLOW:
        return RB_STRING("slow");
    case ORBIT_PICKUP_SHIELD:
        return RB_STRING("shield");
    case ORBIT_PICKUP_SPLIT:
        return RB_STRING("split");
    case ORBIT_PICKUP_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

/* ============================================================================
 * Effects (world units): what answers a bounce, a pickup or a lost ball
 * ========================================================================== */

#define ORBIT_ARC_FLASH_TIME 0.15f /* seconds */
#define ORBIT_RISE           0.80f /* world units a popup climbs over its time */

/*
 * The shake: what each blow adds to the trauma, how fast it drains, how far it
 * goes, how many jolts a second. It is the trauma's square: small blows barely
 * move the screen, big ones jolt it, and it fades out smoothly.
 */
#define ORBIT_TRAUMA_MISS     0.55f
#define ORBIT_TRAUMA_LOST     0.25f
#define ORBIT_TRAUMA_SHIELD   0.30f
#define ORBIT_DRAIN           1.20f /* trauma a second */
#define ORBIT_SHAKE_OFFSET    0.25f /* world units */
#define ORBIT_SHAKE_FREQUENCY 15.0f

static f32 orbit_effect_duration(orbit_effect_type type) {
    switch (type) {
    case ORBIT_EFFECT_SPARK:
        return 0.35f;
    case ORBIT_EFFECT_TAKE:
        return 0.45f;
    case ORBIT_EFFECT_BURST:
        return 0.60f;
    case ORBIT_EFFECT_POINTS:
        return 0.80f;
    case ORBIT_EFFECT_COMBO:
        return 1.00f;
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

/* Capped at 1: blows close together add up, never past the full shake. */
static void orbit_view_blow(orbit_view *view, f32 trauma) {
    view->trauma = fminf(1.0f, view->trauma + trauma);
}

/* Where the ball touched: its center at the contact, pushed by its radius toward `angle`. */
static rb_vec2 orbit_touch_point(const orbit_state *state, const orbit_event *event, f32 angle) {
    return rb_vec2_add(event->point,
                       rb_vec2_scale(rb_vec2_from_angle(angle), state->tuning.ball_radius));
}

static void orbit_draw_ring(rb_renderer *renderer, rb_vec2 center, f32 radius, f32 thickness,
                            rb_color color) {
    rb_renderer_draw_circle(
        renderer,
        &(rb_circle){.center = center, .radius = radius, .thickness = thickness, .color = color});
}

static void orbit_draw_disc(rb_renderer *renderer, rb_vec2 center, f32 radius, rb_color color) {
    rb_renderer_draw_circle(renderer,
                            &(rb_circle){.center = center, .radius = radius, .color = color});
}

static void orbit_draw_effect(rb_renderer *renderer, const orbit_effect *effect) {
    if (effect->type == ORBIT_EFFECT_NONE) {
        return;
    }
    /* 0 as it starts, toward 1 as it ends. */
    f32 t = effect->age / orbit_effect_duration(effect->type);
    f32 fade = 1.0f - t;
    switch (effect->type) {
    case ORBIT_EFFECT_SPARK:
        /* On the arc's middle, the combo's yellow and wider: this one counted. */
        orbit_draw_ring(renderer, effect->point, 0.12f + (effect->value > 0 ? 0.60f : 0.40f) * t,
                        effect->value > 0 ? 0.08f : 0.05f,
                        effect->value > 0 ? orbit_ball_color(fade) : orbit_white(0.8f * fade));
        break;
    case ORBIT_EFFECT_TAKE:
        orbit_draw_disc(renderer, effect->point, 0.28f * fade,
                        orbit_kind_color(effect->kind, 0.6f * fade));
        orbit_draw_ring(renderer, effect->point, 0.28f + 0.60f * t, 0.07f,
                        orbit_kind_color(effect->kind, fade));
        break;
    case ORBIT_EFFECT_BURST:
        orbit_draw_disc(renderer, effect->point, 0.30f * fade, orbit_red(0.5f * fade));
        orbit_draw_ring(renderer, effect->point, 0.20f + 0.80f * t, 0.07f, orbit_red(fade));
        break;
    case ORBIT_EFFECT_POINTS:
    case ORBIT_EFFECT_COMBO:
        /* Text, drawn with the HUD at whole pixels: orbit_draw_popups. */
        break;
    case ORBIT_EFFECT_NONE:
        break;
    }
}

rb_camera2d orbit_view_camera(const orbit_view *view, const rb_camera2d *camera) {
    RB_ASSERT(view != NULL && camera != NULL);
    f32         reach = ORBIT_SHAKE_OFFSET * view->trauma * view->trauma;
    f32         x = view->shake_time * ORBIT_SHAKE_FREQUENCY;
    rb_camera2d shaken = *camera;
    /* A line of noise each: the axes wander apart, not along a diagonal. */
    shaken.center.x += reach * rb_noise_1d(0, x);
    shaken.center.y += reach * rb_noise_1d(1, x);
    return shaken;
}

orbit_pose orbit_view_blend(const orbit_state *previous, const orbit_state *current, f32 alpha) {
    RB_ASSERT(previous != NULL);
    RB_ASSERT(current != NULL);
    orbit_pose pose = {
        .arc_angle = rb_angle_lerp(previous->arc_angle, current->arc_angle, alpha),
        .arc_sweep = rb_lerp(previous->arc_sweep, current->arc_sweep, alpha),
        .ring_radius = rb_lerp(previous->ring_radius, current->ring_radius, alpha),
    };
    for (u32 i = 0; i < current->ball_count; ++i) {
        const orbit_ball *ball = &current->balls[i];
        pose.balls[i] = ball->position;
        for (u32 j = 0; j < previous->ball_count; ++j) {
            if (previous->balls[j].id == ball->id) {
                pose.balls[i] = rb_vec2_lerp(previous->balls[j].position, ball->position, alpha);
            }
        }
    }
    return pose;
}

/* ============================================================================
 * Update
 * ========================================================================== */

/* The event's effects, and its log line. */
static void orbit_view_event(orbit_view *view, const orbit_state *state, const orbit_event *event) {
    switch (event->type) {
    case ORBIT_EVENT_STARTED:
        RB_LOG_INFO("New game: level %u, %u lives", state->level, state->lives);
        break;
    case ORBIT_EVENT_READY:
        RB_LOG_DEBUG("Ready: the ball waits at the center");
        break;
    case ORBIT_EVENT_LAUNCHED:
        RB_LOG_DEBUG("Launched at %.0f degrees, speed %.2f",
                     (double)(event->angle * ORBIT_RADIANS_TO_DEGREES), (double)event->speed);
        break;
    case ORBIT_EVENT_BOUNCED:
        RB_LOG_INFO("Bounce: +%u, score %u, combo %u, speed %.2f, ring %.2f (hit at %+.2f of the "
                    "arc)",
                    event->points, state->score, state->combo, (double)event->speed,
                    (double)state->ring_radius, (double)event->offset);
        orbit_effect_start(view,
                           (orbit_effect){.type = ORBIT_EFFECT_SPARK,
                                          .point = orbit_touch_point(state, event, event->angle),
                                          .value = event->middle ? 1u : 0u});
        view->arc_flash = ORBIT_ARC_FLASH_TIME;
        break;
    case ORBIT_EVENT_BUMPED:
        RB_LOG_DEBUG("Bumped");
        /* The angle is the ball's about the bumper: the touch is back toward it. */
        orbit_effect_start(
            view, (orbit_effect){.type = ORBIT_EFFECT_SPARK,
                                 .point = orbit_touch_point(state, event, event->angle + RB_PI)});
        break;
    case ORBIT_EVENT_SHIELDED:
        RB_LOG_INFO("Shield: the ball saved, the shield gone");
        orbit_effect_start(view,
                           (orbit_effect){.type = ORBIT_EFFECT_TAKE,
                                          .kind = ORBIT_PICKUP_SHIELD,
                                          .point = orbit_touch_point(state, event, event->angle)});
        orbit_view_blow(view, ORBIT_TRAUMA_SHIELD);
        break;
    case ORBIT_EVENT_MISSED:
    case ORBIT_EVENT_BALL_LOST: {
        bool missed = event->type == ORBIT_EVENT_MISSED;
        if (missed) {
            RB_LOG_INFO("Missed by %.1f degrees: %u %s left",
                        (double)(event->offset * ORBIT_RADIANS_TO_DEGREES), state->lives,
                        state->lives == 1 ? "life" : "lives");
        } else {
            RB_LOG_INFO("Ball lost: %u still in play", orbit_balls_in_play(state));
        }
        orbit_effect_start(view,
                           (orbit_effect){.type = ORBIT_EFFECT_BURST,
                                          .point = orbit_touch_point(state, event, event->angle)});
        orbit_view_blow(view, missed ? ORBIT_TRAUMA_MISS : ORBIT_TRAUMA_LOST);
        break;
    }
    case ORBIT_EVENT_APPEARED:
        RB_LOG_DEBUG("Appeared: " RB_STRING_FMT " at %.2f, %.2f",
                     RB_STRING_ARG(orbit_pickup_name(event->kind)), (double)event->point.x,
                     (double)event->point.y);
        break;
    case ORBIT_EVENT_EXPIRED:
        RB_LOG_DEBUG("Expired: " RB_STRING_FMT, RB_STRING_ARG(orbit_pickup_name(event->kind)));
        break;
    case ORBIT_EVENT_TAKEN:
        orbit_effect_start(
            view,
            (orbit_effect){.type = ORBIT_EFFECT_TAKE, .kind = event->kind, .point = event->point});
        if (event->kind == ORBIT_PICKUP_STAR) {
            RB_LOG_INFO("Star: +%u, score %u, combo %u", event->points, state->score, state->combo);
            orbit_effect_start(view, (orbit_effect){.type = ORBIT_EFFECT_POINTS,
                                                    .point = event->point,
                                                    .value = event->points});
        } else {
            RB_LOG_INFO("Power-up: " RB_STRING_FMT, RB_STRING_ARG(orbit_pickup_name(event->kind)));
        }
        break;
    case ORBIT_EVENT_POWER_ENDED:
        RB_LOG_INFO("Over: " RB_STRING_FMT, RB_STRING_ARG(orbit_pickup_name(event->kind)));
        break;
    case ORBIT_EVENT_COMBO:
        RB_LOG_INFO("Combo: x%u", event->value);
        orbit_effect_start(view, (orbit_effect){.type = ORBIT_EFFECT_COMBO,
                                                .point = event->point,
                                                .value = event->value});
        break;
    case ORBIT_EVENT_COMBO_LOST:
        RB_LOG_INFO("Combo lost: it was x%u", event->value);
        break;
    case ORBIT_EVENT_LEVEL:
        RB_LOG_INFO("Level %u", event->value);
        break;
    case ORBIT_EVENT_GAME_OVER:
        RB_LOG_INFO("Game over: level %u, score %u, best %u%s", state->level, state->score,
                    state->progress.best, event->new_best ? " (new)" : "");
        break;
    case ORBIT_EVENT_PAUSED:
        RB_LOG_INFO("Paused");
        break;
    case ORBIT_EVENT_RESUMED:
        RB_LOG_INFO("Resumed: READY, then the ball moves");
        break;
    case ORBIT_EVENT_COUNT:
        break;
    }
}

/* Each ball's last positions, the newest last; a ball seen for the first time starts its own. */
static void orbit_follow_balls(orbit_view *view, const orbit_state *state) {
    orbit_trail trails[ORBIT_MAX_BALLS] = {0};
    for (u32 i = 0; i < state->ball_count; ++i) {
        orbit_trail *trail = &trails[i];
        for (u32 j = 0; j < ORBIT_MAX_BALLS; ++j) {
            if (view->trails[j].ball == state->balls[i].id) {
                *trail = view->trails[j];
            }
        }
        trail->ball = state->balls[i].id;
        if (trail->count == ORBIT_TRAIL_POINTS) {
            for (u32 p = 1; p < ORBIT_TRAIL_POINTS; ++p) {
                trail->points[p - 1] = trail->points[p];
            }
            --trail->count;
        }
        trail->points[trail->count++] = state->balls[i].position;
    }
    for (u32 i = 0; i < ORBIT_MAX_BALLS; ++i) {
        view->trails[i] = trails[i];
    }
}

void orbit_view_update(orbit_view *view, const orbit_state *state, const orbit_events *events,
                       f32 dt) {
    RB_ASSERT(view != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(events != NULL);
    /* Paused, the effects hold where they are, like everything else. */
    if (!state->paused) {
        view->trauma = fmaxf(0.0f, view->trauma - ORBIT_DRAIN * dt);
        view->shake_time += dt;
        view->arc_flash = fmaxf(0.0f, view->arc_flash - dt);
        for (u32 i = 0; i < ORBIT_MAX_EFFECTS; ++i) {
            orbit_effect *effect = &view->effects[i];
            effect->age += dt;
            if (effect->age >= orbit_effect_duration(effect->type)) {
                *effect = (orbit_effect){0};
            }
        }
        orbit_follow_balls(view, state);
    }
    /* In the order they happened within the step: the actions first, then the time. */
    for (u32 i = 0; i < events->count; ++i) {
        orbit_view_event(view, state, &events->items[i]);
    }
}

/* ============================================================================
 * Looks: the pickups and the bumpers, in play and in the legend
 * ========================================================================== */

/* A bar `length` long and `width` thick through `center`, turned by `rotation`. */
static void orbit_draw_bar(rb_renderer *renderer, rb_vec2 center, f32 length, f32 width,
                           f32 rotation, rb_color color) {
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {center.x - length * 0.5f,
                                                            center.y - width * 0.5f, length, width},
                                                   .rotation = rotation,
                                                   .color = color});
}

/* Two squares an eighth of a turn apart: eight points, `radius` from the center to each. */
static void orbit_draw_star(rb_renderer *renderer, rb_vec2 center, f32 radius, f32 rotation,
                            rb_color color) {
    f32 side = radius * sqrtf(2.0f);
    for (u32 i = 0; i < 2; ++i) {
        orbit_draw_bar(renderer, center, side, side, rotation + (f32)i * RB_PI * 0.25f, color);
    }
}

/*
 * A pickup of `radius`, in world units or window pixels as the camera is set,
 * `time` seconds into its animation. The frame around it shows `left`, the
 * share (0 to 1) of its time still to go. A star is the only one without a dark
 * face: the one to look for.
 */
static void orbit_draw_pickup(rb_renderer *renderer, orbit_pickup_kind kind, rb_vec2 center,
                              f32 radius, f32 time, f32 left) {
    rb_color color = orbit_kind_color(kind, 1.0f);
    bool     star = kind == ORBIT_PICKUP_STAR;
    if (!star) {
        orbit_draw_disc(renderer, center, radius, rb_color_srgb(0.10f, 0.11f, 0.17f, 1.0f));
    }
    /* From the top, clockwise; a sweep of 0 would be the whole circle. */
    f32 sweep = 2.0f * RB_PI * rb_clamp(left, 0.001f, 1.0f);
    rb_renderer_draw_circle(renderer,
                            &(rb_circle){.center = center,
                                         .radius = radius * (star ? 1.15f : 1.0f),
                                         .thickness = radius * 0.14f,
                                         .rotation = sweep * 0.5f - RB_PI * 0.5f,
                                         .sweep = sweep,
                                         .color = orbit_kind_color(kind, star ? 0.35f : 1.0f)});
    switch (kind) {
    case ORBIT_PICKUP_STAR:
        orbit_draw_star(renderer, center, radius * 0.82f, time, color);
        orbit_draw_disc(renderer, center, radius * 0.35f, rb_color_srgb(1.0f, 0.95f, 0.75f, 1.0f));
        break;
    case ORBIT_PICKUP_WIDE: {
        /* The arc, opening and closing. */
        f32 open = 0.5f + 0.5f * sinf(time * 3.0f);
        rb_renderer_draw_circle(renderer, &(rb_circle){.center = center,
                                                       .radius = radius * 0.65f,
                                                       .thickness = radius * 0.22f,
                                                       .rotation = -RB_PI * 0.5f,
                                                       .sweep = RB_PI * (0.4f + 0.6f * open),
                                                       .color = color});
        break;
    }
    case ORBIT_PICKUP_SLOW: {
        /* A clock's hands, from its middle outward: the long one turns. */
        rb_vec2 hands[] = {rb_vec2_scale(rb_vec2_from_angle(time), radius * 0.29f),
                           rb_vec2_scale(rb_vec2_from_angle(-RB_PI * 0.5f), radius * 0.20f)};
        orbit_draw_bar(renderer, rb_vec2_add(center, hands[0]), radius * 0.58f, radius * 0.16f,
                       time, color);
        orbit_draw_bar(renderer, rb_vec2_add(center, hands[1]), radius * 0.40f, radius * 0.16f,
                       RB_PI * 0.5f, color);
        break;
    }
    case ORBIT_PICKUP_SHIELD:
        orbit_draw_ring(renderer, center, radius * 0.62f, radius * 0.16f, color);
        orbit_draw_disc(renderer, center, radius * 0.22f, orbit_ball_color(1.0f));
        break;
    case ORBIT_PICKUP_SPLIT:
        for (u32 i = 0; i < 3; ++i) {
            f32 angle = time + (f32)i * 2.0f * RB_PI / 3.0f;
            orbit_draw_disc(
                renderer,
                rb_vec2_add(center, rb_vec2_scale(rb_vec2_from_angle(angle), radius * 0.38f)),
                radius * 0.22f, color);
        }
        break;
    case ORBIT_PICKUP_COUNT:
        break;
    }
}

static void orbit_draw_bumper(rb_renderer *renderer, rb_vec2 center, f32 radius) {
    orbit_draw_disc(renderer, center, radius, rb_color_srgb(0.62f, 0.66f, 0.78f, 1.0f));
    orbit_draw_disc(renderer, center, radius * 0.78f, rb_color_srgb(0.24f, 0.27f, 0.36f, 1.0f));
    orbit_draw_disc(renderer, center, radius * 0.35f, rb_color_srgb(0.62f, 0.66f, 0.78f, 1.0f));
}

/* ============================================================================
 * Field
 * ========================================================================== */

/* The track, the shield around it, the arc. */
static void orbit_draw_arc(const orbit_view *view, const orbit_state *state, const orbit_pose *pose,
                           rb_renderer *renderer) {
    /*
     * The arc and its track lie outside the ring's radius, so the ball's edge
     * meets the arc's inner edge exactly where the rules bounce it.
     */
    f32 outer = pose->ring_radius + ORBIT_ARC_THICKNESS;
    orbit_draw_ring(renderer, state->center, outer, ORBIT_ARC_THICKNESS, orbit_white(0.07f));
    if (state->shield) {
        orbit_draw_ring(renderer, state->center, pose->ring_radius + 0.07f, 0.07f,
                        orbit_kind_color(ORBIT_PICKUP_SHIELD, 0.9f));
    } else {
        orbit_draw_ring(renderer, state->center, pose->ring_radius + 0.015f, 0.03f,
                        orbit_white(0.25f));
    }
    rb_renderer_draw_circle(
        renderer, &(rb_circle){.center = state->center,
                               .radius = outer,
                               .thickness = ORBIT_ARC_THICKNESS,
                               .rotation = pose->arc_angle,
                               .sweep = pose->arc_sweep,
                               .color = orbit_arc_color(view->arc_flash / ORBIT_ARC_FLASH_TIME)});
    /* The stretch that feeds the combo, brighter: what to aim with. */
    rb_renderer_draw_circle(renderer, &(rb_circle){.center = state->center,
                                                   .radius = outer,
                                                   .thickness = ORBIT_ARC_THICKNESS,
                                                   .rotation = pose->arc_angle,
                                                   .sweep = pose->arc_sweep * state->tuning.middle,
                                                   .color = orbit_white(0.45f)});
}

static void orbit_draw_balls(const orbit_view *view, const orbit_state *state,
                             const orbit_pose *pose, rb_renderer *renderer) {
    f32 radius = state->tuning.ball_radius;
    for (u32 i = 0; i < ORBIT_MAX_BALLS; ++i) {
        const orbit_trail *trail = &view->trails[i];
        /* The newest point is the state's own: ahead of where the ball is drawn. */
        for (u32 p = 0; p + 1 < trail->count; ++p) {
            f32 newer = (f32)(p + 1) / (f32)ORBIT_TRAIL_POINTS;
            orbit_draw_disc(renderer, trail->points[p], radius * newer,
                            orbit_ball_color(0.30f * newer));
        }
    }
    for (u32 i = 0; i < state->ball_count; ++i) {
        orbit_draw_disc(renderer, pose->balls[i], radius, orbit_ball_color(1.0f));
    }
}

/* What is inside the ring, each growing to its size as it comes. */
static void orbit_draw_things(const orbit_state *state, rb_renderer *renderer) {
    const orbit_tuning *tuning = &state->tuning;
    f32                 grown =
        state->phase == ORBIT_PHASE_LEVEL ? rb_smoothstep(0.0f, 0.4f, state->phase_time) : 1.0f;
    for (u32 i = 0; i < state->bumper_count; ++i) {
        orbit_draw_bumper(renderer, state->bumpers[i], tuning->bumper_radius * grown);
    }
    for (u32 i = 0; i < state->pickup_count; ++i) {
        const orbit_pickup *pickup = &state->pickups[i];
        f32 lifetime = pickup->kind == ORBIT_PICKUP_STAR ? tuning->star_time : tuning->power_time;
        f32 age = lifetime - pickup->remaining;
        orbit_draw_pickup(renderer, pickup->kind, pickup->position,
                          tuning->pickup_radius * rb_smoothstep(0.0f, 0.2f, age), age,
                          pickup->remaining / lifetime);
    }
}

/* The world, through the camera. */
static void orbit_draw_field(const orbit_view *view, const orbit_state *state,
                             const orbit_pose *pose, const rb_camera2d *camera,
                             rb_renderer *renderer) {
    rb_renderer_set_camera(renderer, camera);
    const rb_vec2 field = state->tuning.field;
    bool          over = state->phase == ORBIT_PHASE_GAME_OVER;
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, field.x, field.y,
                          over ? orbit_over_color(1.0f) : rb_color_srgb(0.07f, 0.08f, 0.11f, 1.0f));
    if (state->slow_left > 0.0f && !over) {
        /* Fading over its last second: the player sees the time come back before it does. */
        rb_renderer_draw_quad(
            renderer, 0.0f, 0.0f, field.x, field.y,
            orbit_kind_color(ORBIT_PICKUP_SLOW, 0.07f * fminf(state->slow_left, 1.0f)));
    }
    orbit_draw_arc(view, state, pose, renderer);
    /* After the game over only the ring is left: its text comes over it. */
    if (!over) {
        orbit_draw_things(state, renderer);
    }
    for (u32 i = 0; i < ORBIT_MAX_EFFECTS; ++i) {
        orbit_draw_effect(renderer, &view->effects[i]);
    }
    if (over) {
        /* The last ball's burst first, then the ring fades: a shrunk one crosses the text. */
        f32 gone = 0.8f * rb_smoothstep(0.0f, 0.6f, state->phase_time);
        rb_renderer_draw_quad(renderer, 0.0f, 0.0f, field.x, field.y, orbit_over_color(gone));
    } else {
        orbit_draw_balls(view, state, pose, renderer);
    }
    /* Under PAUSED and the title's pages the field steps back; resuming, it is back. */
    bool page = state->phase == ORBIT_PHASE_TITLE && state->page != ORBIT_PAGE_MENU;
    if (orbit_is_resumable(state) || page) {
        rb_renderer_draw_quad(renderer, 0.0f, 0.0f, field.x, field.y,
                              rb_color_srgb(0.03f, 0.03f, 0.05f, page ? 0.93f : 0.55f));
    }
    rb_renderer_set_camera(renderer, NULL);
}

/* ============================================================================
 * HUD
 *
 * Window pixels, anchored to the window's edges and center (orbit_hud_layout).
 * Every size below is in pixels of the builtin font, times the HUD's unit:
 * whole numbers times a whole number, from whole-pixel anchors, so the text
 * stays sharp.
 * ========================================================================== */

#define ORBIT_TEXT      8.0f /* a line: the builtin font's own height */
#define ORBIT_BIG_TEXT  16.0f
#define ORBIT_LOGO_TEXT 24.0f
#define ORBIT_PIP_SIDE  7.0f /* as tall as the capitals beside it */
#define ORBIT_PIP_STEP  10.0f
#define ORBIT_ROW       12.0f /* from one line to the next, in the corners */

typedef struct orbit_hud {
    rb_renderer   *renderer;
    const rb_font *font;
    rb_ui_layout   layout;
    rb_arena      *frame; /* where a text is composed: drawn, it is done with */
} orbit_hud;

static void orbit_hud_print(const orbit_hud *hud, rb_vec2 at, f32 size, rb_text_align_x align_x,
                            rb_text_align_y align_y, rb_color color, rb_string text) {
    rb_text_style style = {.font = hud->font,
                           .size = size * hud->layout.unit,
                           .color = color,
                           .align_x = align_x,
                           .align_y = align_y};
    rb_text_draw(hud->renderer, at.x, at.y, &style, text);
}

/* `x`, `y` HUD units from the window's middle, in window pixels. */
static rb_vec2 orbit_hud_at(const orbit_hud *hud, f32 x, f32 y) {
    return (rb_vec2){hud->layout.center.x + x * hud->layout.unit,
                     hud->layout.center.y + y * hud->layout.unit};
}

/* A line centered `dy` HUD units below the window's middle. */
static void orbit_hud_line(const orbit_hud *hud, f32 dy, f32 size, rb_color color, rb_string text) {
    orbit_hud_print(hud, orbit_hud_at(hud, 0.0f, dy), size, RB_TEXT_ALIGN_CENTER,
                    RB_TEXT_ALIGN_MIDDLE, color, text);
}

/* ----------------------------------------------------------------------------
 * The title's pages
 * -------------------------------------------------------------------------- */

/*
 * What is found inside the ring, as it looks and at its size, beside its name
 * and what it does: short, to fit a 4:3 window.
 */
typedef struct orbit_legend_entry {
    rb_string         name;
    rb_string         does; /* the star's after how many, the tuning's */
    orbit_pickup_kind kind; /* COUNT: the bumper */
} orbit_legend_entry;

static const orbit_legend_entry ORBIT_LEGEND[] = {
    {RB_STRING("STAR"), RB_STRING("FOR A LEVEL"), ORBIT_PICKUP_STAR},
    {RB_STRING("WIDE"), RB_STRING("A WIDER ARC"), ORBIT_PICKUP_WIDE},
    {RB_STRING("SLOW"), RB_STRING("SLOWER BALLS"), ORBIT_PICKUP_SLOW},
    {RB_STRING("SHIELD"), RB_STRING("SAVES A BALL"), ORBIT_PICKUP_SHIELD},
    {RB_STRING("SPLIT"), RB_STRING("THREE BALLS"), ORBIT_PICKUP_SPLIT},
    {RB_STRING("BUMPER"), RB_STRING("TURNS THE BALL"), ORBIT_PICKUP_COUNT},
};

/* HUD units from the window's middle. */
#define ORBIT_LEGEND_TOP  (-54.0f)
#define ORBIT_LEGEND_ROW  15.0f
#define ORBIT_LEGEND_ICON (-84.0f)
#define ORBIT_LEGEND_NAME (-70.0f)
#define ORBIT_LEGEND_DOES (-14.0f)
/* A world unit in HUD units, where the field fills a 16:9 window: the icons at their size. */
#define ORBIT_LEGEND_SCALE 20.0f

static void orbit_draw_legend(const orbit_state *state, const orbit_hud *hud) {
    const f32 world = ORBIT_LEGEND_SCALE * hud->layout.unit;
    for (u32 i = 0; i < RB_ARRAY_COUNT(ORBIT_LEGEND); ++i) {
        const orbit_legend_entry *entry = &ORBIT_LEGEND[i];
        f32                       y = ORBIT_LEGEND_TOP + ORBIT_LEGEND_ROW * (f32)i;
        rb_vec2                   icon = orbit_hud_at(hud, ORBIT_LEGEND_ICON, y);
        if (entry->kind == ORBIT_PICKUP_COUNT) {
            orbit_draw_bumper(hud->renderer, icon, state->tuning.bumper_radius * world);
        } else {
            orbit_draw_pickup(hud->renderer, entry->kind, icon, state->tuning.pickup_radius * world,
                              state->phase_time, 1.0f);
        }
        rb_string does = entry->does;
        if (entry->kind == ORBIT_PICKUP_STAR) {
            does = rb_string_format(hud->frame, "%u " RB_STRING_FMT, state->tuning.level_stars,
                                    RB_STRING_ARG(does));
        }
        orbit_hud_print(hud, orbit_hud_at(hud, ORBIT_LEGEND_NAME, y), ORBIT_TEXT,
                        RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_MIDDLE, orbit_white(1.0f), entry->name);
        orbit_hud_print(hud, orbit_hud_at(hud, ORBIT_LEGEND_DOES, y), ORBIT_TEXT,
                        RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_MIDDLE, orbit_white(0.6f), does);
    }
    orbit_hud_line(hud, 38.0f, ORBIT_TEXT, orbit_ball_color(1.0f),
                   RB_STRING("COMBO: STARS, AND BOUNCES"));
    orbit_hud_line(hud, 48.0f, ORBIT_TEXT, orbit_ball_color(1.0f),
                   RB_STRING("ON THE ARC'S BRIGHT MIDDLE"));
}

/*
 * Who made what Orbit plays with: the sounds' authors, as in
 * assets/CREDITS.md (kept in step with it by hand), the font, the engine.
 */
typedef struct orbit_credit {
    rb_string text; /* none: an empty line */
    bool      heading;
} orbit_credit;

static const orbit_credit ORBIT_CREDITS[] = {
    {RB_STRING("SOUNDS: CC0, FROM FREESOUND"), true},
    {RB_STRING("suntemple, jeckkech,"), false},
    {RB_STRING("cabled_mess"), false},
    {RB_STRING_NONE, false},
    {RB_STRING("OTHER SOUNDS AND FONT:"), true},
    {RB_STRING("made for Reborn Engine"), false},
    {RB_STRING_NONE, false},
    {RB_STRING("MADE WITH REBORN ENGINE"), true},
};

static void orbit_draw_credits(const orbit_hud *hud) {
    for (u32 i = 0; i < RB_ARRAY_COUNT(ORBIT_CREDITS); ++i) {
        const orbit_credit *line = &ORBIT_CREDITS[i];
        if (line->text.data != NULL) {
            orbit_hud_line(hud, -38.0f + 11.0f * (f32)i, ORBIT_TEXT,
                           orbit_white(line->heading ? 1.0f : 0.6f), line->text);
        }
    }
}

/*
 * The menu inside the ring, which the field draws around it: its arc turns
 * already, to try the controls. The buttons come from the input layer
 * (orbit_draw_buttons).
 */
static void orbit_draw_title(const orbit_state *state, const orbit_hud *hud) {
    switch (state->page) {
    case ORBIT_PAGE_MENU:
        orbit_hud_line(hud, -34.0f, ORBIT_LOGO_TEXT, orbit_white(1.0f), RB_STRING("ORBIT"));
        orbit_hud_line(hud, -15.0f, ORBIT_TEXT, orbit_white(0.6f), RB_STRING("KEEP THE BALL IN"));
        if (state->progress.best > 0) {
            rb_string line = rb_string_format(hud->frame, "BEST %u", state->progress.best);
            orbit_hud_line(hud, 60.0f, ORBIT_TEXT, orbit_white(0.6f), line);
        }
        break;
    case ORBIT_PAGE_LEGEND:
        orbit_hud_line(hud, -74.0f, ORBIT_BIG_TEXT, orbit_white(1.0f), RB_STRING("LEGEND"));
        orbit_draw_legend(state, hud);
        break;
    case ORBIT_PAGE_CREDITS:
        orbit_hud_line(hud, -64.0f, ORBIT_BIG_TEXT, orbit_white(1.0f), RB_STRING("CREDITS"));
        orbit_draw_credits(hud);
        break;
    }
}

/* ----------------------------------------------------------------------------
 * In a game
 * -------------------------------------------------------------------------- */

/* A row of pips from `left`, the first `held` lit and the others faded: balls or stars. */
static void orbit_draw_pips(const orbit_hud *hud, f32 left, f32 top, u32 held, u32 room,
                            bool stars) {
    f32 u = hud->layout.unit;
    f32 radius = ORBIT_PIP_SIDE * 0.5f * u;
    for (u32 i = 0; i < room; ++i) {
        rb_vec2 center = {left + (f32)i * ORBIT_PIP_STEP * u + radius, top + radius};
        if (stars) {
            /* Opaque: its two squares overlap. */
            orbit_draw_star(hud->renderer, center, radius * 1.2f, 0.0f,
                            i < held ? orbit_kind_color(ORBIT_PICKUP_STAR, 1.0f)
                                     : rb_color_srgb(0.25f, 0.26f, 0.30f, 1.0f));
        } else {
            orbit_draw_disc(hud->renderer, center, radius,
                            i < held ? orbit_ball_color(1.0f) : orbit_white(0.15f));
        }
    }
}

/* A corner's line of text, `row` rows below the top left corner. */
static void orbit_draw_row(const orbit_hud *hud, f32 row, rb_color color, rb_string text) {
    f32 u = hud->layout.unit;
    orbit_hud_print(hud, (rb_vec2){ORBIT_HUD_MARGIN * u, (ORBIT_HUD_MARGIN + row * ORBIT_ROW) * u},
                    ORBIT_TEXT, RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP, color, text);
}

/*
 * Down the left side, clear of the ring: the score, the level and its stars,
 * the multiplier from x2, the power-ups and the seconds they have left. A
 * pip per life in the top right corner, left of the pause button.
 */
static void orbit_draw_status(const orbit_state *state, const orbit_hud *hud) {
    const f32 u = hud->layout.unit;
    const f32 margin = ORBIT_HUD_MARGIN * u;
    rb_string line = rb_string_format(hud->frame, "SCORE %u", state->score);
    orbit_draw_row(hud, 0.0f, orbit_white(1.0f), line);
    line = rb_string_format(hud->frame, "LEVEL %u", state->level);
    orbit_draw_row(hud, 1.0f, orbit_white(0.6f), line);
    orbit_draw_pips(hud, margin, margin + 2.0f * ORBIT_ROW * u, state->stars,
                    state->tuning.level_stars, true);
    u32 multiplier = orbit_multiplier(state);
    if (multiplier > 1) {
        line = rb_string_format(hud->frame, "x%u", multiplier);
        orbit_draw_row(hud, 3.0f, orbit_ball_color(1.0f), line);
    }
    f32 row = 4.5f;
    if (state->wide_left > 0.0f) {
        line = rb_string_format(hud->frame, "WIDE %.0f", (double)ceilf(state->wide_left));
        orbit_draw_row(hud, row++, orbit_kind_color(ORBIT_PICKUP_WIDE, 1.0f), line);
    }
    if (state->slow_left > 0.0f) {
        line = rb_string_format(hud->frame, "SLOW %.0f", (double)ceilf(state->slow_left));
        orbit_draw_row(hud, row++, orbit_kind_color(ORBIT_PICKUP_SLOW, 1.0f), line);
    }
    if (state->shield) {
        orbit_draw_row(hud, row, orbit_kind_color(ORBIT_PICKUP_SHIELD, 1.0f), RB_STRING("SHIELD"));
    }

    /* n pips and the n - 1 gaps between them, ending a margin left of the pause button. */
    u32 lives = state->tuning.lives;
    f32 width = (f32)lives * ORBIT_PIP_STEP - (ORBIT_PIP_STEP - ORBIT_PIP_SIDE);
    f32 left = hud->layout.window.x - margin - (ORBIT_PAUSE_SIDE + ORBIT_HUD_MARGIN + width) * u;
    orbit_draw_pips(hud, left, margin + (ORBIT_PAUSE_SIDE - ORBIT_PIP_SIDE) * 0.5f * u,
                    state->lives, lives, false);
}

/*
 * The points and the multipliers rising from where they were earned: world
 * positions through the camera, then text at whole pixels like the rest of the
 * HUD. Up fast, then slowing (ease-out), fading over the second half.
 */
static void orbit_draw_popups(const orbit_view *view, const rb_camera2d *camera,
                              const orbit_hud *hud) {
    for (u32 i = 0; i < ORBIT_MAX_EFFECTS; ++i) {
        const orbit_effect *effect = &view->effects[i];
        bool                combo = effect->type == ORBIT_EFFECT_COMBO;
        if (effect->type != ORBIT_EFFECT_POINTS && !combo) {
            continue;
        }
        f32 t = effect->age / orbit_effect_duration(effect->type);
        f32 rise = ORBIT_RISE * (1.0f - (1.0f - t) * (1.0f - t));
        f32 alpha = t < 0.5f ? 1.0f : 2.0f * (1.0f - t);
        /* The multiplier starts higher, clear of the points of the same star. */
        rb_vec2   world = {effect->point.x, effect->point.y - rise - (combo ? 0.7f : 0.2f)};
        rb_string text = rb_string_format(hud->frame, combo ? "x%u" : "+%u", effect->value);
        f32       size = combo ? ORBIT_BIG_TEXT : ORBIT_TEXT;
        /* Inside the window: a bounce at the top of the ring keeps its text in sight. */
        rb_vec2 extent = rb_text_measure(
            &(rb_text_style){.font = hud->font, .size = size * hud->layout.unit}, text);
        rb_vec2 at = rb_camera2d_world_to_screen(camera, hud->layout.window, world);
        at.x = floorf(at.x);
        at.y = floorf(fmaxf(at.y, extent.y));
        orbit_hud_print(
            hud, at, size, RB_TEXT_ALIGN_CENTER, RB_TEXT_ALIGN_BOTTOM,
            combo ? orbit_ball_color(alpha) : orbit_kind_color(ORBIT_PICKUP_STAR, alpha), text);
    }
}

/* Over the dark red field; MENU under it is a button, once a click may restart. */
static void orbit_draw_game_over(const orbit_state *state, const orbit_hud *hud) {
    rb_string line;
    orbit_hud_line(hud, -28.0f, ORBIT_BIG_TEXT, orbit_white(1.0f), RB_STRING("GAME OVER"));
    line = rb_string_format(hud->frame, "SCORE %u", state->score);
    orbit_hud_line(hud, -8.0f, ORBIT_TEXT, orbit_white(1.0f), line);
    if (state->new_best) {
        orbit_hud_line(hud, 4.0f, ORBIT_TEXT, orbit_ball_color(1.0f), RB_STRING("NEW BEST"));
    } else {
        line = rb_string_format(hud->frame, "BEST %u", state->progress.best);
        orbit_hud_line(hud, 4.0f, ORBIT_TEXT, orbit_white(0.6f), line);
    }
    line = rb_string_format(hud->frame, "LEVEL %u", state->level);
    orbit_hud_line(hud, 16.0f, ORBIT_TEXT, orbit_white(0.6f), line);
    if (orbit_has_restart_delay_passed(state)) {
        orbit_hud_line(hud, 34.0f, ORBIT_TEXT, orbit_white(0.6f), RB_STRING("CLICK OR SPACE"));
    }
}

/* ----------------------------------------------------------------------------
 * Buttons: the engine says where and how they stand, this is their look
 * -------------------------------------------------------------------------- */

static void orbit_draw_buttons(const orbit_state *state, const orbit_hud *hud, const rb_ui *ui) {
    orbit_buttons buttons;
    orbit_input_buttons(state, hud->layout.window, &buttons);
    const f32 u = hud->layout.unit;
    for (u32 i = 0; i < buttons.list.count; ++i) {
        const rb_ui_widget *button = &buttons.list.items[i];
        rb_rect             r = button->rect;
        rb_ui_state         stands = rb_ui_get_state(ui, &buttons.list, button);
        bool                filled = stands == RB_UI_STATE_HOVERED || stands == RB_UI_STATE_HELD;
        rb_color            dark = rb_color_srgb(0.08f, 0.10f, 0.15f, 1.0f);
        rb_color            blue = orbit_arc_color(0.0f);
        /* Blue on dark; under the mouse, dark on blue; held, on a deeper blue with the same rim. */
        rb_renderer_draw_sprite(
            hud->renderer,
            &(rb_sprite){.rect = r,
                         .color = stands == RB_UI_STATE_HOVERED ? blue
                                  : stands == RB_UI_STATE_HELD
                                      ? rb_color_srgb(0.16f, 0.48f, 0.66f, 1.0f)
                                      : dark,
                         .corner_radius = r.height * 0.5f, /* round ends; a square one is a disc */
                         .border_width = u,
                         .border_color = blue});
        rb_color ink = filled ? dark : orbit_white(1.0f);
        rb_vec2  middle = rb_rect_center(r);
        if (button->label.length == 0) {
            /* The pause button's two bars, two units wide, with one between them. */
            rb_renderer_draw_quad(hud->renderer, middle.x - 2.5f * u, middle.y - 2.5f * u, 2.0f * u,
                                  5.0f * u, ink);
            rb_renderer_draw_quad(hud->renderer, middle.x + 0.5f * u, middle.y - 2.5f * u, 2.0f * u,
                                  5.0f * u, ink);
        } else {
            orbit_hud_print(hud, middle, ORBIT_TEXT, RB_TEXT_ALIGN_CENTER, RB_TEXT_ALIGN_MIDDLE,
                            ink, button->label);
        }
    }
}

void orbit_view_draw(const orbit_view *view, const orbit_state *previous,
                     const orbit_state *current, f32 alpha, const rb_camera2d *camera,
                     const rb_font *font, rb_vec2 target, const rb_ui *ui, rb_arena *frame,
                     rb_renderer *renderer) {
    RB_ASSERT(view != NULL);
    RB_ASSERT(previous != NULL && current != NULL);
    RB_ASSERT(camera != NULL);
    RB_ASSERT(font != NULL);
    RB_ASSERT(ui != NULL);
    RB_ASSERT(frame != NULL);
    const orbit_pose pose = orbit_view_blend(previous, current, alpha);
    orbit_draw_field(view, current, &pose, camera, renderer);

    const orbit_hud hud = {
        .renderer = renderer, .font = font, .layout = orbit_hud_layout(target), .frame = frame};
    if (orbit_is_in_game(current)) {
        orbit_draw_popups(view, camera, &hud);
        orbit_draw_status(current, &hud);
        /* Above the middle: clear of a ball that waits there. */
        rb_string banner = RB_STRING_NONE;
        if (orbit_is_resumable(current)) {
            banner = RB_STRING("PAUSED");
        } else if (current->paused || current->phase == ORBIT_PHASE_READY) {
            banner = RB_STRING("READY");
        } else if (current->phase == ORBIT_PHASE_LEVEL) {
            banner = rb_string_format(frame, "LEVEL %u", current->level);
        }
        if (banner.data != NULL) {
            orbit_hud_line(&hud, -20.0f, ORBIT_BIG_TEXT, orbit_white(1.0f), banner);
        }
    } else if (current->phase == ORBIT_PHASE_TITLE) {
        orbit_draw_title(current, &hud);
    } else {
        orbit_draw_game_over(current, &hud);
    }
    orbit_draw_buttons(current, &hud, ui);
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
