/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 3.1, vectors and bounces. A ball moves each step and reflects off the
 * inside of a ring; its trail draws the path. A needle points at the mouse. A
 * bead on the ring runs after the needle the shorter way, at most half a turn
 * per second: slow enough to see it cross the left side, where the angle jumps
 * from +pi to -pi, without going round. A bar orbits the ring, turned by the
 * angle that places it. The ball and the bead are drawn between their last two
 * steps.
 */
#include "sandbox.h"

#include <math.h>

#define VECTORS_RING_X      176.0f
#define VECTORS_RING_Y      190.0f
#define VECTORS_RING_RADIUS 96.0f /* where the ball's edge bounces: the ring's inner edge */
#define VECTORS_BALL_RADIUS 5.6f
#define VECTORS_BALL_SPEED  120.0f /* units per second */

#define VECTORS_NEEDLE_LENGTH 72.0f
#define VECTORS_NEEDLE_DEAD   4.0f /* the mouse this close to the center gives no direction */

#define VECTORS_BEAD_RADIUS 6.0f
#define VECTORS_BEAD_SPEED  RB_PI /* radians per second */

#define VECTORS_TRAIL_EVERY 3u /* steps between two dots */

/* One turn of the orbiting bar, in seconds of game time. */
#define VECTORS_ORBIT_PERIOD_S 4u

/*
 * Above the ring's center, launched 20 degrees below the horizontal (a
 * positive angle turns clockwise: y points down). Off the center line, so the
 * bounces draw a star instead of going back and forth on a diameter.
 */
static void vectors_init(sandbox_state *game, rb_app *app) {
    (void)app;
    sandbox_vectors *v = &game->vectors;
    v->ball = (rb_vec2){VECTORS_RING_X, VECTORS_RING_Y - 48.0f};
    v->ball_previous = v->ball;
    v->ball_velocity = rb_vec2_scale(rb_vec2_from_angle(RB_PI / 9.0f), VECTORS_BALL_SPEED);
}

/*
 * The ball moves, then bounces if it has reached the ring while going
 * outward. The ring's wall at the ball faces along the line from the center,
 * so that direction, normalized, is the normal.
 */
static void vectors_update_ball(sandbox_vectors *v, rb_app *app, f32 dt) {
    rb_vec2 center = {VECTORS_RING_X, VECTORS_RING_Y};
    v->ball_previous = v->ball;
    v->ball = rb_vec2_add(v->ball, rb_vec2_scale(v->ball_velocity, dt));

    rb_vec2 offset = rb_vec2_sub(v->ball, center);
    rb_vec2 normal = rb_vec2_normalize(offset);
    /*
     * Only while going outward: a step can leave the ball a little past the
     * wall, and bouncing there again would send it back out, stuck on the ring.
     */
    if (rb_vec2_length(offset) >= VECTORS_RING_RADIUS - VECTORS_BALL_RADIUS &&
        rb_vec2_dot(v->ball_velocity, normal) > 0.0f) {
        v->ball_velocity = rb_vec2_reflect(v->ball_velocity, normal);
        ++v->bounces;
    }

    if (rb_app_get_step_index(app) % VECTORS_TRAIL_EVERY == 0) {
        v->trail[v->trail_next] = v->ball;
        v->trail_next = (v->trail_next + 1) % SANDBOX_TRAIL_DOTS;
        if (v->trail_count < SANDBOX_TRAIL_DOTS) {
            ++v->trail_count;
        }
    }
}

/* The mouse's direction from the ring's center; on the center it has none, the bead's holds. */
static f32 vectors_needle(const sandbox_vectors *v, rb_vec2 mouse) {
    rb_vec2 offset = rb_vec2_sub(mouse, (rb_vec2){VECTORS_RING_X, VECTORS_RING_Y});
    return rb_vec2_length(offset) < VECTORS_NEEDLE_DEAD ? v->bead : rb_vec2_angle(offset);
}

/*
 * The needle's angle, reached the shorter way. rb_angle_wrap turns the raw
 * difference, which can be almost a whole turn, into the turn of at most half a
 * turn that gets there; capped per step, the bead sweeps toward it.
 */
static void vectors_update_bead(sandbox_vectors *v, f32 needle, f32 dt) {
    f32 most = VECTORS_BEAD_SPEED * dt;
    v->bead_previous = v->bead;
    v->bead = rb_angle_wrap(v->bead + rb_clamp(rb_angle_wrap(needle - v->bead), -most, most));
}

static void vectors_update(sandbox_state *game, rb_app *app, f32 dt) {
    sandbox_vectors *v = &game->vectors;
    vectors_update_ball(v, app, dt);
    rb_vec2 mouse = sandbox_gallery_mouse(game, app, &SANDBOX_HALL_VECTORS);
    vectors_update_bead(v, vectors_needle(v, mouse), dt);
}

static void vectors_draw_ring(const sandbox_vectors *v, rb_renderer *renderer, f32 alpha,
                              f32 needle, f32 orbit_turn) {
    rb_vec2 center = {VECTORS_RING_X, VECTORS_RING_Y};
    /* Its inner edge where the ball bounces: the ball touches the ring, never overlaps it. */
    const f32 thickness = 2.8f;
    rb_renderer_draw_circle(renderer, &(rb_circle){.center = center,
                                                   .radius = VECTORS_RING_RADIUS + thickness,
                                                   .thickness = thickness,
                                                   .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.6f)});

    /* Oldest first, fading in toward the ball. */
    u32 oldest = (v->trail_next + SANDBOX_TRAIL_DOTS - v->trail_count) % SANDBOX_TRAIL_DOTS;
    for (u32 i = 0; i < v->trail_count; ++i) {
        f32 fade = (f32)(i + 1) / (f32)v->trail_count;
        rb_renderer_draw_circle(
            renderer, &(rb_circle){.center = v->trail[(oldest + i) % SANDBOX_TRAIL_DOTS],
                                   .radius = 2.0f,
                                   .color = rb_color_srgb(1.0f, 0.85f, 0.3f, 0.6f * fade)});
    }

    rb_vec2 tip_half = rb_vec2_scale(rb_vec2_from_angle(needle), VECTORS_NEEDLE_LENGTH * 0.5f);
    rb_vec2 needle_mid = rb_vec2_add(center, tip_half);
    rb_renderer_draw_sprite(renderer,
                            &(rb_sprite){.rect = {needle_mid.x - VECTORS_NEEDLE_LENGTH * 0.5f,
                                                  needle_mid.y - 1.6f, VECTORS_NEEDLE_LENGTH, 3.2f},
                                         .rotation = needle,
                                         .color = rb_color_srgb(0.55f, 0.95f, 0.6f, 0.8f)});
    rb_renderer_draw_circle(renderer,
                            &(rb_circle){.center = center,
                                         .radius = 4.8f,
                                         .color = rb_color_srgb(0.55f, 0.95f, 0.6f, 1.0f)});

    /* On the middle of the ring's thickness. */
    f32     bead = rb_angle_lerp(v->bead_previous, v->bead, alpha);
    rb_vec2 bead_offset =
        rb_vec2_scale(rb_vec2_from_angle(bead), VECTORS_RING_RADIUS + thickness * 0.5f);
    rb_renderer_draw_circle(renderer,
                            &(rb_circle){.center = rb_vec2_add(center, bead_offset),
                                         .radius = VECTORS_BEAD_RADIUS,
                                         .color = rb_color_srgb(0.55f, 0.95f, 0.6f, 1.0f)});

    rb_vec2 ball = rb_vec2_lerp(v->ball_previous, v->ball, alpha);
    rb_renderer_draw_circle(renderer,
                            &(rb_circle){.center = ball,
                                         .radius = VECTORS_BALL_RADIUS,
                                         .color = rb_color_srgb(1.0f, 0.85f, 0.3f, 1.0f)});

    /* Placed by its angle and turned by the same: it lies along x, so it points at the center. */
    const f32 bar_length = 24.0f;
    const f32 bar_thickness = 6.4f;
    f32       orbit_angle = orbit_turn * 2.0f * RB_PI;
    rb_vec2   orbit = rb_vec2_add(
        center, rb_vec2_scale(rb_vec2_from_angle(orbit_angle), VECTORS_RING_RADIUS + 28.0f));
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {orbit.x - bar_length * 0.5f, orbit.y - bar_thickness * 0.5f,
                                        bar_length, bar_thickness},
                               .rotation = orbit_angle,
                               .color = rb_color_srgb(0.3f, 0.7f, 1.0f, 1.0f)});
}

static void vectors_draw(const sandbox_state *game, const sandbox_view *view) {
    const sandbox_vectors *v = &game->vectors;
    /* From the mouse as this frame has it, not from a step: no delay of ours. */
    f32 needle = vectors_needle(v, view->mouse);
    vectors_draw_ring(v, view->renderer, (f32)view->alpha, needle,
                      sandbox_game_phase(view->app, view->alpha, VECTORS_ORBIT_PERIOD_S));
    if (view->font == NULL) {
        return;
    }
    /* The speed is the velocity's length, which every reflection keeps. */
    const f32     left = 344.0f;
    rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_string     text = rb_string_format(view->frame, "SPEED   %.1f\nBOUNCES %u\nNEEDLE  %d",
                                          (double)rb_vec2_length(v->ball_velocity), v->bounces,
                                          (int)lroundf(needle * 180.0f / RB_PI));
    rb_text_draw(view->renderer, left, 64.0f, &value, text);

    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(view->renderer, left, 150.0f, &caption,
                 RB_STRING("The ball reflects off the ring:\n"
                           "v' = v - 2 (v . n) n, n the unit\n"
                           "normal, the line from the center.\n"
                           "\n"
                           "The needle points at the mouse.\n"
                           "The bead runs after it at its own\n"
                           "speed, the shorter way:\n"
                           "rb_angle_wrap.\n"
                           "\n"
                           "The bar is placed by its angle and\n"
                           "turned by the same one: a sprite."));
}

const sandbox_hall SANDBOX_HALL_VECTORS = {
    .name = RB_STRING("vectors"),
    .title = RB_STRING("VECTORS AND BOUNCES"),
    .keys = RB_STRING("move the mouse: needle"),
    .init = vectors_init,
    .update = vectors_update,
    .draw = vectors_draw,
};
