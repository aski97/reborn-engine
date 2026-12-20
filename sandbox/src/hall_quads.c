/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 1.1, quads and sprites: a row of squares around the hue wheel; a
 * checkerboard texture turning on its center and a village from an image file,
 * sharp or blurred by their filter (T); a square rolling across the hall; a
 * soft glow under the mouse, blending with what it covers.
 */
#include "sandbox.h"

#include <reborn/core/log.h>
#include <reborn/image/image.h>

#define QUADS_SIDE         32.0f
#define QUADS_CHECKER_SIDE 8u    /* texels */
#define QUADS_CHECKER_SIZE 96.0f /* 12 units a texel */
/* Two pieces of the sheet, in its pixels: houses, and trees with mushrooms. */
#define QUADS_HOUSES    ((rb_rect){0.0f, 64.0f, 128.0f, 64.0f})
#define QUADS_TREES     ((rb_rect){64.0f, 0.0f, 32.0f, 48.0f})
#define QUADS_GLOW_SIDE 32u
#define QUADS_GLOW_SIZE 64.0f

/* One turn of the row around the hue wheel, in seconds of game time. */
#define QUADS_ROW_PERIOD_S 12u
/* One trip across the hall and back for the rolling square. */
#define QUADS_ROLL_PERIOD_S 4u
/* One turn of the checkerboard on its center. */
#define QUADS_SPIN_PERIOD_S 10u

/* 8x8 squares in two tones, a red one in the top-left corner to show which way is up. */
static rb_texture quads_create_checker(rb_renderer *renderer, rb_texture_filter filter) {
    u8 pixels[QUADS_CHECKER_SIDE * QUADS_CHECKER_SIDE * 4];
    for (u32 y = 0; y < QUADS_CHECKER_SIDE; ++y) {
        for (u32 x = 0; x < QUADS_CHECKER_SIDE; ++x) {
            u8  *p = &pixels[(y * QUADS_CHECKER_SIDE + x) * 4];
            u8   tone = (x + y) % 2 == 0 ? 230 : 60;
            bool corner = x == 0 && y == 0;
            p[0] = corner ? 230 : tone;
            p[1] = corner ? 40 : tone;
            p[2] = corner ? 40 : tone;
            p[3] = 255;
        }
    }
    return rb_texture_create(renderer, &(rb_texture_desc){.width = QUADS_CHECKER_SIDE,
                                                          .height = QUADS_CHECKER_SIDE,
                                                          .pixels = pixels,
                                                          .filter = filter});
}

/* A sheet of pixel art, from its PNG file. */
static rb_texture quads_load_sheet(rb_renderer *renderer, rb_texture_filter filter) {
    rb_image_data sheet;
    if (!rb_image_load(RB_STRING("images/tiny_town.png"),
                       &(rb_image_load_desc){.root = RB_FILE_ROOT_ASSETS}, &sheet)) {
        return (rb_texture){0};
    }
    rb_texture texture =
        rb_texture_create(renderer, &(rb_texture_desc){.width = sheet.image.width,
                                                       .height = sheet.image.height,
                                                       .pixels = sheet.image.pixels,
                                                       .filter = filter});
    rb_image_data_free(&sheet);
    return texture;
}

/*
 * White, opaque at the center and transparent at the edge: alpha (1 - d^2)^2,
 * d the distance from the center as a fraction of the radius. No square root.
 */
static rb_texture quads_create_glow(rb_renderer *renderer) {
    u8        pixels[QUADS_GLOW_SIDE * QUADS_GLOW_SIDE * 4];
    const f32 radius = (f32)QUADS_GLOW_SIDE * 0.5f;
    for (u32 y = 0; y < QUADS_GLOW_SIDE; ++y) {
        for (u32 x = 0; x < QUADS_GLOW_SIDE; ++x) {
            /* From the pixel's center: +0.5. */
            f32 dx = ((f32)x + 0.5f - radius) / radius;
            f32 dy = ((f32)y + 0.5f - radius) / radius;
            f32 d2 = dx * dx + dy * dy;
            f32 a = d2 < 1.0f ? (1.0f - d2) * (1.0f - d2) : 0.0f;
            u8 *p = &pixels[(y * QUADS_GLOW_SIDE + x) * 4];
            p[0] = p[1] = p[2] = 255;
            p[3] = (u8)(a * 255.0f + 0.5f);
        }
    }
    return rb_texture_create(renderer, &(rb_texture_desc){.width = QUADS_GLOW_SIDE,
                                                          .height = QUADS_GLOW_SIDE,
                                                          .pixels = pixels,
                                                          .filter = RB_TEXTURE_FILTER_LINEAR});
}

/* A failure is logged; a zero handle draws a plain quad, so the sandbox goes on. */
static void quads_init(sandbox_state *game, rb_app *app) {
    game->quads.filter = RB_TEXTURE_FILTER_NEAREST;
    game->quads.checker = quads_create_checker(rb_app_get_renderer(app), game->quads.filter);
    game->quads.sheet = quads_load_sheet(rb_app_get_renderer(app), game->quads.filter);
    game->quads.glow = quads_create_glow(rb_app_get_renderer(app));
}

static void quads_shutdown(sandbox_state *game, rb_app *app) {
    rb_texture_destroy(rb_app_get_renderer(app), game->quads.checker);
    rb_texture_destroy(rb_app_get_renderer(app), game->quads.sheet);
    rb_texture_destroy(rb_app_get_renderer(app), game->quads.glow);
}

static void quads_key(sandbox_state *game, rb_app *app, rb_key key) {
    if (key != RB_KEY_T) {
        return;
    }
    rb_renderer   *renderer = rb_app_get_renderer(app);
    sandbox_quads *quads = &game->quads;
    quads->filter = quads->filter == RB_TEXTURE_FILTER_NEAREST ? RB_TEXTURE_FILTER_LINEAR
                                                               : RB_TEXTURE_FILTER_NEAREST;
    rb_texture_destroy(renderer, quads->checker);
    quads->checker = quads_create_checker(renderer, quads->filter);
    rb_texture_destroy(renderer, quads->sheet);
    quads->sheet = quads_load_sheet(renderer, quads->filter);
    RB_LOG_INFO("Textures' filter: %s (T)",
                quads->filter == RB_TEXTURE_FILTER_NEAREST ? "nearest" : "linear");
}

static void quads_caption(const sandbox_view *view, f32 x, f32 y, rb_text_align_x align,
                          rb_string text) {
    if (view->font == NULL) {
        return;
    }
    rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    style.align_x = align;
    rb_text_draw(view->renderer, x, y, &style, text);
}

static void quads_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;

    f32 row_hue = sandbox_game_phase(view->app, view->alpha, QUADS_ROW_PERIOD_S);
    for (u32 i = 0; i < 6; ++i) {
        f32 h = row_hue + (f32)i / 6.0f;
        h = h >= 1.0f ? h - 1.0f : h;
        rb_renderer_draw_quad(renderer, left + (f32)i * (QUADS_SIDE + 8.0f), 52.0f, QUADS_SIDE,
                              QUADS_SIDE, sandbox_hsv(h, 0.7f, 0.9f));
    }
    quads_caption(view, left, 94.0f, RB_TEXT_ALIGN_LEFT,
                  RB_STRING("QUADS: around the hue wheel, in sRGB"));

    /*
     * 8 texels across 96 units, turning clockwise. The red texel in its
     * top-left corner shows which way; turned, the nearest filter leaves jagged
     * texel edges, the linear one smooths them (T).
     */
    f32       spin = sandbox_game_phase(view->app, view->alpha, QUADS_SPIN_PERIOD_S);
    rb_vec2   checker = {SANDBOX_HALL_WIDTH - 100.0f, 118.0f};
    const f32 half = QUADS_CHECKER_SIZE * 0.5f;
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {checker.x - half, checker.y - half,
                                                            QUADS_CHECKER_SIZE, QUADS_CHECKER_SIZE},
                                                   .rotation = spin * 2.0f * RB_PI,
                                                   .texture = game->quads.checker,
                                                   .color = SANDBOX_WHITE});
    quads_caption(view, checker.x, 196.0f, RB_TEXT_ALIGN_CENTER,
                  game->quads.filter == RB_TEXTURE_FILTER_NEAREST
                      ? RB_STRING("TEXTURE: nearest (T)")
                      : RB_STRING("TEXTURE: linear (T)"));

    /* One texture, two of its images; enlarged so that their pixels stay whole on the window. */
    rb_rect houses = {left, 118.0f, QUADS_HOUSES.width * 1.5f, QUADS_HOUSES.height * 1.5f};
    rb_rect trees = {left + houses.width, 118.0f, QUADS_TREES.width * 2.0f,
                     QUADS_TREES.height * 2.0f};
    rb_renderer_draw_quad(renderer, left, 118.0f, houses.width + trees.width, houses.height,
                          rb_color_srgb(0.75f, 0.9f, 0.6f, 1.0f));
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = houses,
                                                   .texture = game->quads.sheet,
                                                   .source = QUADS_HOUSES,
                                                   .color = SANDBOX_WHITE});
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = trees,
                                                   .texture = game->quads.sheet,
                                                   .source = QUADS_TREES,
                                                   .color = SANDBOX_WHITE});
    quads_caption(view, left, 218.0f, RB_TEXT_ALIGN_LEFT,
                  RB_STRING("IMAGE: from a PNG file, the same filter (T)"));

    /*
     * Rolling like a wheel on the floor: there and back across the hall, the
     * angle the distance over the radius, so it turns clockwise going right.
     */
    f32 roll = sandbox_game_phase(view->app, view->alpha, QUADS_ROLL_PERIOD_S);
    f32 there_and_back = roll < 0.5f ? roll * 2.0f : 2.0f - roll * 2.0f;
    f32 x = left + there_and_back * (SANDBOX_HALL_WIDTH - 2.0f * left - QUADS_SIDE);
    rb_renderer_draw_sprite(renderer,
                            &(rb_sprite){.rect = {x, 236.0f, QUADS_SIDE, QUADS_SIDE},
                                         .rotation = (x - left) / (QUADS_SIDE * 0.5f),
                                         .color = rb_color_srgb(0.95f, 0.95f, 0.95f, 1.0f)});
    quads_caption(view, left, 282.0f, RB_TEXT_ALIGN_LEFT,
                  RB_STRING("SPRITE: a rectangle turned about its center"));
    quads_caption(view, left, 300.0f, RB_TEXT_ALIGN_LEFT,
                  RB_STRING("GLOW: a texture's alpha blending with what is under the mouse"));

    /* Drawn last: on top of the others, which show through where the glow fades. */
    if (view->mouse_inside) {
        rb_renderer_draw_sprite(renderer,
                                &(rb_sprite){.rect = {view->mouse.x - QUADS_GLOW_SIZE * 0.5f,
                                                      view->mouse.y - QUADS_GLOW_SIZE * 0.5f,
                                                      QUADS_GLOW_SIZE, QUADS_GLOW_SIZE},
                                             .texture = game->quads.glow,
                                             .color = SANDBOX_YELLOW});
    }
}

const sandbox_hall SANDBOX_HALL_QUADS = {
    .name = RB_STRING("quads"),
    .title = RB_STRING("QUADS AND SPRITES"),
    .keys = RB_STRING("T texture filter"),
    .init = quads_init,
    .shutdown = quads_shutdown,
    .draw = quads_draw,
    .key = quads_key,
};
