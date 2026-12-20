/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 1.2, circles: every kind, two rows of three, animated on game time. Top:
 * a disc, a ring, a sector filling clockwise from the top like a timer. Bottom:
 * an arc turning along a faint ring and a ring changing size, as Orbit's do,
 * then thin concentric rings. Their edges stay smooth at any size: the wheel
 * zooms.
 */
#include "sandbox.h"

#include <math.h>

#define CIRCLES_RADIUS 44.0f
#define CIRCLES_STEP   150.0f /* between two centers */
#define CIRCLES_LEFT   170.0f /* the first center */
#define CIRCLES_TOP    112.0f
#define CIRCLES_BOTTOM 244.0f

/* One turn of the animations, in seconds of game time. */
#define CIRCLES_PERIOD_S 4u

static void circles_caption(const sandbox_view *view, f32 x, f32 y, rb_string text) {
    if (view->font == NULL) {
        return;
    }
    rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    style.align_x = RB_TEXT_ALIGN_CENTER;
    rb_text_draw(view->renderer, x, y + CIRCLES_RADIUS + 10.0f, &style, text);
}

static void circles_draw(const sandbox_state *game, const sandbox_view *view) {
    (void)game;
    rb_renderer *renderer = view->renderer;
    const f32    r = CIRCLES_RADIUS;
    const f32    x0 = CIRCLES_LEFT;
    const f32    x1 = CIRCLES_LEFT + CIRCLES_STEP;
    const f32    x2 = CIRCLES_LEFT + 2.0f * CIRCLES_STEP;
    f32      angle = sandbox_game_phase(view->app, view->alpha, CIRCLES_PERIOD_S) * 2.0f * RB_PI;
    rb_color white = SANDBOX_WHITE;
    rb_color faint = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.15f);

    rb_renderer_draw_circle(renderer,
                            &(rb_circle){.center = {x0, CIRCLES_TOP},
                                         .radius = r,
                                         .color = rb_color_srgb(1.0f, 0.55f, 0.25f, 1.0f)});
    circles_caption(view, x0, CIRCLES_TOP, RB_STRING("DISC"));
    rb_renderer_draw_circle(
        renderer,
        &(rb_circle){.center = {x1, CIRCLES_TOP}, .radius = r, .thickness = 6.0f, .color = white});
    circles_caption(view, x1, CIRCLES_TOP, RB_STRING("RING"));
    /*
     * The timer starts from the top (-pi/2); a sector is placed by its middle,
     * half of what it has filled further on. A sweep of 0 is the whole circle,
     * so the empty timer is not drawn.
     */
    rb_vec2 timer = {x2, CIRCLES_TOP};
    rb_renderer_draw_circle(renderer, &(rb_circle){.center = timer, .radius = r, .color = faint});
    if (angle > 0.0f) {
        rb_renderer_draw_circle(renderer, &(rb_circle){.center = timer,
                                                       .radius = r,
                                                       .rotation = -RB_PI * 0.5f + angle * 0.5f,
                                                       .sweep = angle,
                                                       .color = SANDBOX_GREEN});
    }
    circles_caption(view, x2, CIRCLES_TOP, RB_STRING("SECTOR"));

    rb_vec2 paddle = {x0, CIRCLES_BOTTOM};
    rb_renderer_draw_circle(
        renderer, &(rb_circle){.center = paddle, .radius = r, .thickness = 10.0f, .color = faint});
    rb_renderer_draw_circle(renderer, &(rb_circle){.center = paddle,
                                                   .radius = r,
                                                   .thickness = 10.0f,
                                                   .rotation = angle,
                                                   .sweep = RB_PI / 3.0f,
                                                   .color = rb_color_srgb(0.3f, 0.7f, 1.0f, 1.0f)});
    circles_caption(view, x0, CIRCLES_BOTTOM, RB_STRING("ARC"));
    /* From an eighth of the radius to all of it and back, easing at both ends. */
    f32 pulse = 0.5f - 0.5f * cosf(angle);
    rb_renderer_draw_circle(renderer, &(rb_circle){.center = {x1, CIRCLES_BOTTOM},
                                                   .radius = r * (0.125f + 0.875f * pulse),
                                                   .thickness = 4.0f,
                                                   .color = white});
    circles_caption(view, x1, CIRCLES_BOTTOM, RB_STRING("RING, ANY RADIUS"));
    /* A unit thick: two pixels at the default zoom, still round at a fraction of one. */
    for (u32 i = 1; i <= 5; ++i) {
        rb_renderer_draw_circle(renderer, &(rb_circle){.center = {x2, CIRCLES_BOTTOM},
                                                       .radius = r * (f32)i / 5.0f,
                                                       .thickness = 1.0f,
                                                       .color = white});
    }
    circles_caption(view, x2, CIRCLES_BOTTOM, RB_STRING("THIN RINGS"));
}

const sandbox_hall SANDBOX_HALL_CIRCLES = {
    .name = RB_STRING("circles"),
    .title = RB_STRING("CIRCLES"),
    .keys = RB_STRING("wheel: zoom in"),
    .draw = circles_draw,
};
