/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 1.3, rounded corners and borders: what a sprite's two fields make of a
 * rectangle, three rows of four. Top: the radius, from square corners to round
 * ends. Middle, over a colored band: a thin border, a translucent shape of one
 * even color, a translucent border with the fill under it, a border alone.
 * Bottom: a texture cut by the corners, turned, made into a disc, and a size
 * that changes while radius and border stay. The wheel zooms on the edges.
 */
#include "sandbox.h"

#include <math.h>

#define CORNERS_COLUMNS 4u
#define CORNERS_STEP    157.0f /* between two columns */
#define CORNERS_WIDTH   136.0f
#define CORNERS_HEIGHT  56.0f
#define CORNERS_TOP     46.0f
#define CORNERS_MIDDLE  138.0f
#define CORNERS_BOTTOM  230.0f
#define CORNERS_SIDE    76.0f /* the bottom row's squares */

/* One turn of the card, and one change of size there and back, in seconds of game time. */
#define CORNERS_PERIOD_S 8u

static rb_rect corners_place(u32 column, f32 top) {
    return (rb_rect){SANDBOX_HALL_MARGIN + (f32)column * CORNERS_STEP, top, CORNERS_WIDTH,
                     CORNERS_HEIGHT};
}

/* `width` x `height` about the middle of a column of the bottom row, for a centered sprite. */
static rb_rect corners_centered(u32 column, f32 width, f32 height) {
    return (rb_rect){corners_place(column, 0.0f).x + CORNERS_WIDTH * 0.5f,
                     CORNERS_BOTTOM + CORNERS_SIDE * 0.5f, width, height};
}

static void corners_caption(const sandbox_view *view, u32 column, f32 y, rb_string text) {
    if (view->font == NULL) {
        return;
    }
    rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    style.align_x = RB_TEXT_ALIGN_CENTER;
    rb_text_draw(view->renderer, corners_place(column, 0.0f).x + CORNERS_WIDTH * 0.5f, y, &style,
                 text);
}

static void corners_draw_radii(const sandbox_view *view) {
    static const f32 radii[CORNERS_COLUMNS] = {0.0f, 8.0f, 18.0f, CORNERS_HEIGHT * 0.5f};
    for (u32 i = 0; i < CORNERS_COLUMNS; ++i) {
        rb_renderer_draw_sprite(view->renderer,
                                &(rb_sprite){.rect = corners_place(i, CORNERS_TOP),
                                             .color = rb_color_srgb(0.25f, 0.45f, 0.75f, 1.0f),
                                             .corner_radius = radii[i],
                                             .border_width = 3.0f,
                                             .border_color = SANDBOX_BLUE});
        rb_string text = rb_string_format(view->frame, "RADIUS %.0f", (double)radii[i]);
        corners_caption(view, i, CORNERS_TOP + CORNERS_HEIGHT + 8.0f, text);
    }
}

static void corners_draw_borders(const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    /* Behind them, to tell what is translucent. */
    const u32 cells = 16;
    const f32 cell = (SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN) / (f32)cells;
    for (u32 i = 0; i < cells; ++i) {
        rb_renderer_draw_quad(renderer, SANDBOX_HALL_MARGIN + (f32)i * cell,
                              CORNERS_MIDDLE + CORNERS_HEIGHT * 0.5f - 10.0f, cell, 20.0f,
                              sandbox_hsv((f32)i / (f32)cells, 0.7f, 0.6f));
    }
    const rb_color dark = rb_color_srgb(0.08f, 0.10f, 0.15f, 1.0f);
    const rb_color half = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.5f);
    const f32      caption = CORNERS_MIDDLE + CORNERS_HEIGHT + 8.0f;

    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = corners_place(0, CORNERS_MIDDLE),
                                                   .color = dark,
                                                   .corner_radius = 12.0f,
                                                   .border_width = 1.0f,
                                                   .border_color = SANDBOX_WHITE});
    corners_caption(view, 0, caption, RB_STRING("BORDER 1"));
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = corners_place(1, CORNERS_MIDDLE),
                                                   .color = half,
                                                   .corner_radius = CORNERS_HEIGHT * 0.5f});
    corners_caption(view, 1, caption, RB_STRING("ONE EVEN COLOR"));
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = corners_place(2, CORNERS_MIDDLE),
                                                   .color = SANDBOX_RED,
                                                   .corner_radius = 16.0f,
                                                   .border_width = 10.0f,
                                                   .border_color = half});
    corners_caption(view, 2, caption, RB_STRING("OVER THE FILL"));
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = corners_place(3, CORNERS_MIDDLE),
                                                   .corner_radius = 16.0f,
                                                   .border_width = 10.0f,
                                                   .border_color = half});
    corners_caption(view, 3, caption, RB_STRING("BORDER ALONE"));
}

static void corners_draw_textured(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    f32          turn = sandbox_game_phase(view->app, view->alpha, CORNERS_PERIOD_S) * 2.0f * RB_PI;
    /* The quads hall's checkerboard: T changes its filter there, and here. */
    rb_sprite card = {.rect = corners_centered(0, CORNERS_SIDE, CORNERS_SIDE),
                      .centered = true,
                      .texture = game->quads.checker,
                      .color = SANDBOX_WHITE,
                      .corner_radius = 16.0f,
                      .border_width = 3.0f,
                      .border_color = SANDBOX_YELLOW};
    const f32 caption = CORNERS_BOTTOM + CORNERS_SIDE + 14.0f;

    rb_renderer_draw_sprite(renderer, &card);
    corners_caption(view, 0, caption, RB_STRING("TEXTURE"));
    card.rect = corners_centered(1, CORNERS_SIDE, CORNERS_SIDE);
    card.rotation = turn;
    rb_renderer_draw_sprite(renderer, &card);
    corners_caption(view, 1, caption, RB_STRING("TURNED"));
    card.rect = corners_centered(2, CORNERS_SIDE, CORNERS_SIDE);
    card.rotation = 0.0f;
    card.corner_radius = CORNERS_SIDE * 0.5f;
    rb_renderer_draw_sprite(renderer, &card);
    corners_caption(view, 2, caption, RB_STRING("A DISC"));
    /* From 40% of the size to all of it and back, easing at both ends. */
    f32 grown = 0.7f - 0.3f * cosf(turn);
    rb_renderer_draw_sprite(
        renderer,
        &(rb_sprite){.rect = corners_centered(3, CORNERS_WIDTH * grown, CORNERS_SIDE * grown),
                     .centered = true,
                     .color = rb_color_srgb(0.12f, 0.35f, 0.18f, 1.0f),
                     .corner_radius = 12.0f,
                     .border_width = 3.0f,
                     .border_color = SANDBOX_GREEN});
    corners_caption(view, 3, caption, RB_STRING("ANY SIZE"));
}

static void corners_draw(const sandbox_state *game, const sandbox_view *view) {
    corners_draw_radii(view);
    corners_draw_borders(view);
    corners_draw_textured(game, view);
}

const sandbox_hall SANDBOX_HALL_CORNERS = {
    .name = RB_STRING("corners"),
    .title = RB_STRING("CORNERS AND BORDERS"),
    .keys = RB_STRING("wheel: zoom in"),
    .draw = corners_draw,
};
