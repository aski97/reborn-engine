/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 1.5, sprite sheets: the whole sheet, a frame around the cells that show
 * now; a cell flipped each way; the cells of a walk in their order; a farmer who
 * walks there and back, drawn facing right only, past a sprinkler; a sprite
 * placed by its corner and one by its center, both turning.
 */
#include "sandbox.h"

#include <reborn/renderer/animation.h>
#include <reborn/renderer/sprite_sheet.h>

#define SPRITES_CELL  16.0f
#define SPRITES_TOP   48.0f
#define SPRITES_ZOOM  2.0f  /* the whole sheet */
#define SPRITES_SIDE  48.0f /* a cell in the panels on the right */
#define SPRITES_RIGHT 420.0f
#define SPRITES_STEP  52.0f
/* The grass at the bottom: the walk, then the two ways to place a sprite. */
#define SPRITES_GRASS_TOP    240.0f
#define SPRITES_GRASS_HEIGHT 72.0f
#define SPRITES_WALK_WIDTH   384.0f
#define SPRITES_FARMER       64.0f

/* There and back, in seconds of game time: whole rounds of both animations, which never jump. */
#define SPRITES_WALK_PERIOD_S 9u
#define SPRITES_TURN_PERIOD_S 8u

static const rb_sprite_sheet SPRITES_SHEET = {
    .columns = 12, .cell_width = SPRITES_CELL, .cell_height = SPRITES_CELL};

#define SPRITES_STANDING 6u /* the farmer facing right */
#define SPRITES_TULIP    15u

/* Standing, a step, standing, the other step. */
static const u32          SPRITES_WALK_CELLS[] = {6, 7, 6, 8};
static const rb_animation SPRITES_WALK = {.cells = SPRITES_WALK_CELLS,
                                          .cell_count = RB_ARRAY_COUNT(SPRITES_WALK_CELLS),
                                          .cell_time = 0.15f};
static const u32          SPRITES_WATER_CELLS[] = {37, 38};
static const rb_animation SPRITES_WATER = {.cells = SPRITES_WATER_CELLS,
                                           .cell_count = RB_ARRAY_COUNT(SPRITES_WATER_CELLS),
                                           .cell_time = 0.25f};

static void sprites_init(sandbox_state *game, rb_app *app) {
    game->sprites.sheet = sandbox_load_texture(
        rb_app_get_renderer(app), RB_STRING("images/seedling.png"), RB_TEXTURE_FILTER_NEAREST);
}

static void sprites_shutdown(sandbox_state *game, rb_app *app) {
    rb_texture_destroy(rb_app_get_renderer(app), game->sprites.sheet);
}

static void sprites_caption(const sandbox_view *view, f32 x, f32 y, rb_text_align_x align,
                            rb_string text) {
    if (view->font == NULL) {
        return;
    }
    rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    style.align_x = align;
    rb_text_draw(view->renderer, x, y, &style, text);
}

static void sprites_draw_grass(rb_renderer *renderer, rb_rect r) {
    rb_renderer_draw_quad(renderer, r.x, r.y, r.width, r.height,
                          rb_color_srgb(0.55f, 0.75f, 0.45f, 1.0f));
}

/* A frame around a cell, outside its pixels. */
static void sprites_draw_frame(rb_renderer *renderer, rb_rect r) {
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {r.x - 2.0f, r.y - 2.0f, r.width + 4.0f, r.height + 4.0f},
                               .border_width = 2.0f,
                               .border_color = SANDBOX_YELLOW});
}

/* The whole sheet, and where in it the cells of the two animations are now. */
static void sprites_draw_sheet(const sandbox_view *view, rb_texture sheet, const u32 *cells,
                               u32 count) {
    rb_vec2 size = rb_texture_get_size(view->renderer, sheet);
    rb_rect place = {SANDBOX_HALL_MARGIN, SPRITES_TOP, size.x * SPRITES_ZOOM,
                     size.y * SPRITES_ZOOM};
    sprites_draw_grass(view->renderer, place);
    rb_renderer_draw_sprite(view->renderer,
                            &(rb_sprite){.rect = place, .texture = sheet, .color = SANDBOX_WHITE});
    for (u32 i = 0; i < count; ++i) {
        rb_rect region = rb_sprite_sheet_cell_region(&SPRITES_SHEET, cells[i]);
        sprites_draw_frame(view->renderer,
                           (rb_rect){place.x + region.x * SPRITES_ZOOM,
                                     place.y + region.y * SPRITES_ZOOM, region.width * SPRITES_ZOOM,
                                     region.height * SPRITES_ZOOM});
    }
    sprites_caption(view, place.x, place.y + place.height + 8.0f, RB_TEXT_ALIGN_LEFT,
                    rb_string_format(view->frame, "SHEET: %.0fx%.0f, the cells showing framed",
                                     (double)size.x, (double)size.y));
}

static void sprites_draw_flips(const sandbox_view *view, rb_texture sheet) {
    static const struct {
        rb_string name;
        bool      x;
        bool      y;
    } flips[] = {{RB_STRING("AS IS"), false, false},
                 {RB_STRING("X"), true, false},
                 {RB_STRING("Y"), false, true},
                 {RB_STRING("BOTH"), true, true}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(flips); ++i) {
        rb_rect r = {SPRITES_RIGHT + (f32)i * SPRITES_STEP, SPRITES_TOP, SPRITES_SIDE,
                     SPRITES_SIDE};
        sprites_draw_grass(view->renderer, r);
        rb_renderer_draw_sprite(view->renderer, &(rb_sprite){.rect = r,
                                                             .texture = sheet,
                                                             .source = rb_sprite_sheet_cell_region(
                                                                 &SPRITES_SHEET, SPRITES_STANDING),
                                                             .flip_x = flips[i].x,
                                                             .flip_y = flips[i].y,
                                                             .color = SANDBOX_WHITE});
        sprites_caption(view, r.x + r.width * 0.5f, r.y + r.height + 8.0f, RB_TEXT_ALIGN_CENTER,
                        flips[i].name);
    }
    sprites_caption(view, SPRITES_RIGHT, SPRITES_TOP + SPRITES_SIDE + 20.0f, RB_TEXT_ALIGN_LEFT,
                    RB_STRING("FLIPPED: the same cell"));
}

/* The walk's cells side by side; the one that shows now has the frame. */
static void sprites_draw_order(const sandbox_view *view, rb_texture sheet, f32 time) {
    const f32 top = SPRITES_TOP + 88.0f;
    u32       now = (u32)(time / SPRITES_WALK.cell_time) % SPRITES_WALK.cell_count;
    for (u32 i = 0; i < SPRITES_WALK.cell_count; ++i) {
        rb_rect r = {SPRITES_RIGHT + (f32)i * SPRITES_STEP, top, SPRITES_SIDE, SPRITES_SIDE};
        u32     cell = SPRITES_WALK.cells[i];
        sprites_draw_grass(view->renderer, r);
        rb_renderer_draw_sprite(view->renderer, &(rb_sprite){.rect = r,
                                                             .texture = sheet,
                                                             .source = rb_sprite_sheet_cell_region(
                                                                 &SPRITES_SHEET, cell),
                                                             .color = SANDBOX_WHITE});
        if (i == now) {
            sprites_draw_frame(view->renderer, r);
        }
        sprites_caption(view, r.x + r.width * 0.5f, top + r.height + 8.0f, RB_TEXT_ALIGN_CENTER,
                        rb_string_format(view->frame, "%u", cell));
    }
    sprites_caption(view, SPRITES_RIGHT, top + SPRITES_SIDE + 20.0f, RB_TEXT_ALIGN_LEFT,
                    RB_STRING("ANIMATION: cells in order"));
}

static void sprites_draw_walk(const sandbox_view *view, rb_texture sheet, u32 farmer, u32 water) {
    rb_renderer *renderer = view->renderer;
    rb_rect      grass = {SANDBOX_HALL_MARGIN, SPRITES_GRASS_TOP, SPRITES_WALK_WIDTH,
                          SPRITES_GRASS_HEIGHT};
    f32          middle = grass.y + grass.height * 0.5f;
    sprites_draw_grass(renderer, grass);
    rb_renderer_draw_sprite(
        renderer,
        &(rb_sprite){.rect = {rb_rect_center(grass).x, middle, SPRITES_FARMER, SPRITES_FARMER},
                     .centered = true,
                     .texture = sheet,
                     .source = rb_sprite_sheet_cell_region(&SPRITES_SHEET, water),
                     .color = SANDBOX_WHITE});
    f32  phase = sandbox_game_phase(view->app, view->alpha, SPRITES_WALK_PERIOD_S);
    bool back = phase >= 0.5f;
    f32  way = back ? 2.0f - phase * 2.0f : phase * 2.0f;
    f32  x = grass.x + SPRITES_FARMER * 0.5f + way * (grass.width - SPRITES_FARMER);
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {x, middle, SPRITES_FARMER, SPRITES_FARMER},
                               .centered = true,
                               .texture = sheet,
                               .source = rb_sprite_sheet_cell_region(&SPRITES_SHEET, farmer),
                               .flip_x = back,
                               .color = SANDBOX_WHITE});
    sprites_caption(view, grass.x, grass.y + grass.height + 8.0f, RB_TEXT_ALIGN_LEFT,
                    RB_STRING("WALK: drawn facing right, flipped to go back"));
}

/* The same place, marked by a dot, for a sprite's corner and for another's center. */
static void sprites_draw_places(const sandbox_view *view, rb_texture sheet) {
    rb_renderer *renderer = view->renderer;
    rb_rect      grass = {SPRITES_RIGHT, SPRITES_GRASS_TOP, 4.0f * SPRITES_STEP - 4.0f,
                          SPRITES_GRASS_HEIGHT};
    const f32    side = 32.0f;
    f32          turn = sandbox_game_phase(view->app, view->alpha, SPRITES_TURN_PERIOD_S);
    sprites_draw_grass(renderer, grass);
    for (u32 i = 0; i < 2; ++i) {
        rb_vec2 at = {grass.x + grass.width * (i == 0 ? 0.25f : 0.75f),
                      grass.y + grass.height * 0.5f};
        rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {at.x, at.y, side, side},
                                                       .centered = i == 1,
                                                       .rotation = turn * 2.0f * RB_PI,
                                                       .texture = sheet,
                                                       .source = rb_sprite_sheet_cell_region(
                                                           &SPRITES_SHEET, SPRITES_TULIP),
                                                       .color = SANDBOX_WHITE});
        rb_renderer_draw_circle(renderer,
                                &(rb_circle){.center = at, .radius = 2.0f, .color = SANDBOX_WHITE});
        sprites_caption(view, at.x, grass.y + grass.height + 8.0f, RB_TEXT_ALIGN_CENTER,
                        i == 0 ? RB_STRING("CORNER") : RB_STRING("CENTERED"));
    }
}

static void sprites_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_texture sheet = game->sprites.sheet;
    f32        time = sandbox_game_phase(view->app, view->alpha, SPRITES_WALK_PERIOD_S) *
                      (f32)SPRITES_WALK_PERIOD_S;
    const u32  cells[] = {rb_animation_cell_at(&SPRITES_WALK, time),
                          rb_animation_cell_at(&SPRITES_WATER, time)};
    sprites_draw_sheet(view, sheet, cells, RB_ARRAY_COUNT(cells));
    sprites_draw_flips(view, sheet);
    sprites_draw_order(view, sheet, time);
    sprites_draw_walk(view, sheet, cells[0], cells[1]);
    sprites_draw_places(view, sheet);
}

const sandbox_hall SANDBOX_HALL_SPRITES = {
    .name = RB_STRING("sprites"),
    .title = RB_STRING("SPRITE SHEETS"),
    .init = sprites_init,
    .shutdown = sprites_shutdown,
    .draw = sprites_draw,
};
