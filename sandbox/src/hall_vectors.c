/*
 * Hall 3.1, vectors and bounces (ADR 0026, 0030). A ball moves each step and
 * reflects off the inside of a ring; its trail draws the path. A needle turns
 * toward the mouse the shorter way, at most half a turn per second, so
 * crossing the left side (where the angle jumps from +pi to -pi) shows. A bar
 * orbits the ring, turned by the angle that places it. The ball and the
 * needle are drawn between their last two steps (ADR 0011).
 */
#include "sandbox.h"

#include <math.h>
#include <stdio.h>

#define VECTORS_RING_X      176.0f
#define VECTORS_RING_Y      190.0f
#define VECTORS_RING_RADIUS 96.0f /* where the ball's edge bounces: the ring's inner edge */
#define VECTORS_BALL_RADIUS 5.6f
#define VECTORS_BALL_SPEED  120.0f /* units per second */

#define VECTORS_NEEDLE_LENGTH 72.0f
#define VECTORS_NEEDLE_SPEED  RB_PI /* radians per second */
#define VECTORS_NEEDLE_DEAD   4.0f  /* the mouse this close to the center gives no direction */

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

    if (rb_app_step_index(app) % VECTORS_TRAIL_EVERY == 0) {
        v->trail[v->trail_next] = v->ball;
        v->trail_next = (v->trail_next + 1) % SANDBOX_TRAIL_DOTS;
        if (v->trail_count < SANDBOX_TRAIL_DOTS) {
            ++v->trail_count;
        }
    }
}

/*
 * The mouse's angle about the ring's center, reached the shorter way.
 * rb_angle_wrap turns the raw difference, which can be almost a whole turn,
 * into the turn of at most half a turn that gets there; capped per step, the
 * needle sweeps toward it.
 */
static void vectors_update_needle(sandbox_vectors *v, rb_vec2 mouse, f32 dt) {
    rb_vec2 offset = rb_vec2_sub(mouse, (rb_vec2){VECTORS_RING_X, VECTORS_RING_Y});
    v->needle_previous = v->needle;
    if (rb_vec2_length(offset) < VECTORS_NEEDLE_DEAD) {
        return;
    }
    f32 turn = rb_angle_wrap(rb_vec2_angle(offset) - v->needle);
    f32 most = VECTORS_NEEDLE_SPEED * dt;
    turn = rb_clamp(turn, -most, most);
    v->needle = rb_angle_wrap(v->needle + turn);
}

static void vectors_update(sandbox_state *game, rb_app *app, f32 dt) {
    vectors_update_ball(&game->vectors, app, dt);
    vectors_update_needle(&game->vectors, sandbox_gallery_mouse(game, app, &sandbox_hall_vectors),
                          dt);
}

static void vectors_draw_ring(const sandbox_vectors *v, rb_renderer *renderer, f32 alpha,
                              f32 orbit_turn) {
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

    /*
     * Blended by the shorter turn: by the raw difference, a needle going from
     * 3.1 to -3.1 would be drawn pointing right for a frame, through 0.
     */
    f32 needle = rb_lerp(v->needle_previous,
                         v->needle_previous + rb_angle_wrap(v->needle - v->needle_previous), alpha);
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
    vectors_draw_ring(v, view->renderer, (f32)view->alpha,
                      sandbox_game_phase(view->app, view->alpha, VECTORS_ORBIT_PERIOD_S));
    if (view->font == NULL) {
        return;
    }
    /* The speed is the velocity's length, which every reflection keeps. */
    const f32     left = 344.0f;
    rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    char          text[64];
    snprintf(text, sizeof(text), "SPEED   %.1f\nBOUNCES %u\nNEEDLE  %d",
             (double)rb_vec2_length(v->ball_velocity), v->bounces,
             (int)lroundf(v->needle * 180.0f / RB_PI));
    rb_text_draw(view->renderer, left, 64.0f, &value, text);

    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(view->renderer, left, 150.0f, &caption,
                 "The ball reflects off the ring:\n"
                 "v' = v - 2 (v . n) n, n the unit\n"
                 "normal, the line from the center.\n"
                 "\n"
                 "The needle turns toward the mouse\n"
                 "the shorter way: rb_angle_wrap.\n"
                 "\n"
                 "The bar is placed by its angle and\n"
                 "turned by the same one: a sprite.\n"
                 "\n"
                 "Ball and needle: drawn between\n"
                 "their last two steps (alpha).");
}

const sandbox_hall sandbox_hall_vectors = {
    .name = "vectors",
    .title = "VECTORS AND BOUNCES",
    .keys = "mouse: needle",
    .init = vectors_init,
    .update = vectors_update,
    .draw = vectors_draw,
};
