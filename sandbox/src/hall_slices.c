/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 1.7, an image cut in nine: a painted frame, enlarged, with its cuts; the
 * same frame on a panel that changes size, stretched whole and cut in nine (C
 * shows the cuts there too). Below: three scales on one size, the image flipped,
 * a panel that turns, one that gets smaller than its corners. A gem of another
 * color in each corner tells them apart.
 */
#include "sandbox.h"

#include <reborn/core/log.h>

#include <math.h>

#define SLICES_TOP      48.0f
#define SLICES_IMAGE    120.0f /* the image's side, 5 times as large */
#define SLICES_WIDTH    224.0f /* the largest of the panels that change size */
#define SLICES_SMALLEST 40.0f  /* ... and the side of the smallest */
#define SLICES_WHOLE    268.0f /* the middle of each */
#define SLICES_NINE     508.0f
#define SLICES_BOTTOM   236.0f
#define SLICES_PANEL    72.0f /* the bottom row's panels */
#define SLICES_HEIGHT   60.0f

/* A change of size there and back, and a turn, in seconds of game time. */
#define SLICES_PERIOD_S 8u

/* How the image is painted: the bottom has a lip under the frame. */
static const rb_sprite_slice SLICES_FRAME = {
    .left = 7.0f, .top = 7.0f, .right = 7.0f, .bottom = 9.0f};

static void slices_init(sandbox_state *game, rb_app *app) {
    game->slices.frame =
        rb_assets_load_texture(rb_app_get_assets(app), RB_STRING("images/frame.png"), NULL);
}

/* The four cuts over a frame whose pixels are `scale` units large, a little past its edges. */
static void slices_draw_cuts(const sandbox_view *view, rb_rect r, f32 scale) {
    const f32 past = 4.0f;
    const f32 line = 1.0f;
    const f32 xs[] = {r.x + SLICES_FRAME.left * scale,
                      r.x + r.width - SLICES_FRAME.right * scale - line};
    const f32 ys[] = {r.y + SLICES_FRAME.top * scale,
                      r.y + r.height - SLICES_FRAME.bottom * scale - line};
    for (u32 i = 0; i < 2; ++i) {
        rb_renderer_draw_quad(view->renderer, xs[i], r.y - past, line, r.height + 2.0f * past,
                              SANDBOX_YELLOW);
        rb_renderer_draw_quad(view->renderer, r.x - past, ys[i], r.width + 2.0f * past, line,
                              SANDBOX_YELLOW);
    }
}

static void slices_draw_image(const sandbox_view *view, rb_texture frame) {
    rb_vec2 size = rb_texture_get_size(view->renderer, frame);
    rb_rect place = {SANDBOX_HALL_MARGIN, SLICES_TOP, SLICES_IMAGE, SLICES_IMAGE};
    rb_renderer_draw_sprite(view->renderer,
                            &(rb_sprite){.rect = place, .texture = frame, .color = SANDBOX_WHITE});
    if (size.x > 0.0f) {
        slices_draw_cuts(view, place, place.width / size.x);
    }
    sandbox_caption(
        view, rb_rect_center(place).x, place.y + place.height + 12.0f, RB_TEXT_ALIGN_CENTER,
        rb_string_format(view->frame, "%.0fx%.0f, ITS CUTS", (double)size.x, (double)size.y));
}

/* A panel about the middle of its place, its sides whole and even: no edge between two pixels. */
static rb_rect slices_panel(f32 x, f32 y, f32 width, f32 height) {
    width = 2.0f * roundf(width * 0.5f);
    height = 2.0f * roundf(height * 0.5f);
    return (rb_rect){x - width * 0.5f, y - height * 0.5f, width, height};
}

/* The same rectangle twice: what the cuts are for. */
static void slices_draw_sizes(const sandbox_view *view, rb_texture frame, f32 grown, bool cuts) {
    f32       width = SLICES_SMALLEST + (SLICES_WIDTH - SLICES_SMALLEST) * grown;
    f32       height = SLICES_SMALLEST + (SLICES_IMAGE - SLICES_SMALLEST) * grown;
    const f32 middle = SLICES_TOP + SLICES_IMAGE * 0.5f;
    const f32 caption = SLICES_TOP + SLICES_IMAGE + 12.0f;
    rb_sprite panel = {.rect = slices_panel(SLICES_WHOLE, middle, width, height),
                       .texture = frame,
                       .color = SANDBOX_WHITE};
    rb_renderer_draw_sprite(view->renderer, &panel);
    sandbox_caption(view, SLICES_WHOLE, caption, RB_TEXT_ALIGN_CENTER,
                    RB_STRING("STRETCHED WHOLE"));
    panel.rect = slices_panel(SLICES_NINE, middle, width, height);
    panel.slice = SLICES_FRAME;
    rb_renderer_draw_sprite(view->renderer, &panel);
    if (cuts) {
        slices_draw_cuts(view, panel.rect, 1.0f);
    }
    sandbox_caption(view, SLICES_NINE, caption, RB_TEXT_ALIGN_CENTER, RB_STRING("CUT IN NINE"));
}

static void slices_draw_others(const sandbox_view *view, rb_texture frame, f32 phase, f32 grown) {
    const f32 middle = SLICES_BOTTOM + SLICES_HEIGHT * 0.5f;
    const f32 caption = SLICES_BOTTOM + SLICES_HEIGHT + 24.0f;
    const f32 step = 88.0f;
    f32       x = SANDBOX_HALL_MARGIN + SLICES_PANEL * 0.5f;
    rb_sprite panel = {.texture = frame, .slice = SLICES_FRAME, .color = SANDBOX_WHITE};
    for (u32 scale = 1; scale <= 3; ++scale) {
        panel.rect = slices_panel(x, middle, SLICES_PANEL, SLICES_HEIGHT);
        panel.slice_scale = (f32)scale;
        rb_renderer_draw_sprite(view->renderer, &panel);
        sandbox_caption(view, x, caption, RB_TEXT_ALIGN_CENTER,
                        rb_string_format(view->frame, "SCALE %u", scale));
        x += step;
    }
    panel.slice_scale = 1.0f;

    x += 16.0f;
    panel.rect = slices_panel(x, middle, SLICES_PANEL, SLICES_HEIGHT);
    panel.flip_x = true;
    rb_renderer_draw_sprite(view->renderer, &panel);
    sandbox_caption(view, x, caption, RB_TEXT_ALIGN_CENTER, RB_STRING("FLIPPED"));
    panel.flip_x = false;

    x += step + 12.0f;
    panel.rect = slices_panel(x, middle, SLICES_PANEL, SLICES_HEIGHT);
    panel.rotation = phase * 2.0f * RB_PI;
    rb_renderer_draw_sprite(view->renderer, &panel);
    sandbox_caption(view, x, caption, RB_TEXT_ALIGN_CENTER, RB_STRING("TURNED"));
    panel.rotation = 0.0f;

    /* Down to 6 units, where corners of 14 across and 16 down do not fit. */
    x += step + 20.0f;
    f32 side = 6.0f + (SLICES_HEIGHT - 6.0f) * grown;
    panel.rect = slices_panel(x, middle, side, side);
    rb_renderer_draw_sprite(view->renderer, &panel);
    sandbox_caption(view, x, caption, RB_TEXT_ALIGN_CENTER, RB_STRING("CORNERS SHRINK"));
}

static void slices_draw(const sandbox_state *game, const sandbox_view *view) {
    f32 phase = sandbox_game_phase(view->app, view->alpha, SLICES_PERIOD_S);
    f32 grown = 0.5f - 0.5f * cosf(phase * 2.0f * RB_PI);
    slices_draw_image(view, game->slices.frame);
    slices_draw_sizes(view, game->slices.frame, grown, game->slices.cuts);
    slices_draw_others(view, game->slices.frame, phase, grown);
}

static void slices_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)app;
    if (key == RB_KEY_C) {
        game->slices.cuts = !game->slices.cuts;
        RB_LOG_INFO("Cuts on the panel: %s (C)", game->slices.cuts ? "on" : "off");
    }
}

const sandbox_hall SANDBOX_HALL_SLICES = {
    .name = RB_STRING("slices"),
    .title = RB_STRING("AN IMAGE CUT IN NINE"),
    .keys = RB_STRING("C cuts"),
    .init = slices_init,
    .draw = slices_draw,
    .key = slices_key,
};
