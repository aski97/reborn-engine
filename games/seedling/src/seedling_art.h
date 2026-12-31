/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's pictures: which one stands for each thing, and how one is drawn, in the garden
 * and in the interface over it. The two are drawn by seedling_view.h and
 * seedling_interface.h; where each picture is in the images, by seedling_sheets.h.
 */
#ifndef SEEDLING_ART_H
#define SEEDLING_ART_H

#include <reborn/asset/assets.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>
#include <reborn/text/text.h>

#include "seedling_rules.h"
#include "seedling_sheets.h"

typedef enum seedling_sheet {
    SEEDLING_SHEET_TILES, /* what fits a cell: plants, soil, fences, tools; seedling_tile */
    SEEDLING_SHEET_FARMER,
    SEEDLING_SHEET_CUSTOMERS,
    SEEDLING_SHEET_PROPS, /* what may be larger than a cell: trees, buildings; seedling_prop */
    SEEDLING_SHEET_COUNT,
} seedling_sheet;

/* What the game is drawn with, beside the map's own. */
typedef struct seedling_art {
    rb_texture     sheets[SEEDLING_SHEET_COUNT];
    rb_texture     pieces; /* of the interface; seedling_piece */
    const rb_font *font;   /* the game's own, for all it writes */
} seedling_art;

typedef struct seedling_picture {
    seedling_sheet sheet;
    u32            cell;
} seedling_picture;

/* ============================================================================
 * What stands for what
 * ========================================================================== */

/* How a plant looks at each point of its life, and what comes of it. */
typedef struct seedling_plant_tiles {
    seedling_tile sprout; /* until half way */
    seedling_tile half;
    seedling_tile ripe; /* the harvest too */
    seedling_tile dead;
    seedling_tile seeds;
    seedling_tile piece; /* small, on the stall's shelves */
} seedling_plant_tiles;

/* `plant` is not NONE. */
const seedling_plant_tiles *seedling_art_plant(seedling_plant plant);

seedling_picture seedling_art_tile(u32 tile);
seedling_picture seedling_art_prop(seedling_prop prop);

/* The tool at `level`, one it has; a hand at 0, for who has none. */
seedling_picture seedling_art_tool(seedling_tool tool, u32 level);

/* What is built, as it stands in the garden; not NONE. */
seedling_picture seedling_art_building(seedling_building building);

/* What the action is done with. */
seedling_picture seedling_art_action(const seedling_state *state, seedling_action action);

/*
 * Why something was refused, which is not NONE: the next tool to get for `obstacle`, the seeds
 * of `plant`, the can empty, or the farmer's when it is full or the plant is still wet, a hoe
 * crossed out where the land is not the farmer's, the sign of a lot too dear, a well where a
 * sprinkler has no water.
 */
seedling_picture seedling_art_refusal(const seedling_state *state, seedling_refusal refusal,
                                      seedling_obstacle obstacle, seedling_plant plant);

/* ============================================================================
 * Drawing: only inside the game's `render`
 * ========================================================================== */

/* Where the picture is in the image of its sheet. */
rb_rect seedling_art_source(seedling_picture picture);

/* White, for a picture as it is; `alpha` below 1 shows what is under it. */
rb_color seedling_art_white(f32 alpha);

/* A picture with its top left at (x, y), a pixel of the art `scale` units of the space large. */
void seedling_art_draw_picture(const seedling_art *art, seedling_picture picture, f32 x, f32 y,
                               f32 scale, rb_color color, rb_renderer *renderer);

/* The farmer to the shoulders, SEEDLING_CELL wide and high, its top left at (x, y): who speaks. */
void seedling_art_draw_portrait(const seedling_art *art, f32 x, f32 y, f32 scale,
                                rb_renderer *renderer);

/*
 * A piece of the interface as large as `rect`. `scale` is for one cut in nine: how large a
 * pixel of its corners is, in units of the space.
 */
void seedling_art_draw_piece(const seedling_art *art, seedling_piece piece, rb_rect rect, f32 scale,
                             rb_renderer *renderer);

/* The piece as it is, its center on `middle`: a pixel of the art `scale` units of the space large.
 */
void seedling_art_draw_piece_at(const seedling_art *art, seedling_piece piece, rb_vec2 middle,
                                f32 scale, rb_renderer *renderer);

/* The same, of a coin. */
void seedling_art_draw_coin(const seedling_art *art, rb_vec2 middle, f32 scale,
                            rb_renderer *renderer);

/* Between the point a bubble is of and its box, in units. */
#define SEEDLING_BUBBLE_GAP 4.0f

/*
 * A speech bubble over `point`, or under it, whose tail points there. Its box, still
 * empty: as large as `size`, a pixel of the art `unit` units of the space large.
 */
rb_rect seedling_art_draw_bubble(const seedling_art *art, rb_vec2 point, bool below, rb_vec2 size,
                                 f32 unit, rb_renderer *renderer);

/* The game's letters, for `font`: the asset manager's. NULL (logged) when they cannot be loaded. */
const rb_font *seedling_art_load_font(rb_assets *assets);

/*
 * The game's letters at their own size, a pixel of the font being a `unit`, their middle at
 * the height they are drawn at; `faded`, for what cannot be had now.
 */
rb_text_style seedling_art_text_style(const seedling_art *art, f32 unit, bool faded);

#endif /* SEEDLING_ART_H */
