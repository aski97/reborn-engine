/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The table of the pictures, and the few ways one is drawn. */
#include "seedling_art.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/renderer/sprite_sheet.h>

/* The props are not in cells: SEEDLING_PROPS. */
static const rb_sprite_sheet ART_SHEETS[SEEDLING_SHEET_COUNT] = {
    [SEEDLING_SHEET_TILES] = {.columns = SEEDLING_TILE_COLUMNS,
                              .cell_width = SEEDLING_CELL,
                              .cell_height = SEEDLING_CELL},
    [SEEDLING_SHEET_FARMER] = {.columns = SEEDLING_FARMER_COLUMNS,
                               .cell_width = SEEDLING_CELL,
                               .cell_height = SEEDLING_PERSON_HEIGHT},
    [SEEDLING_SHEET_CUSTOMERS] = {.columns = SEEDLING_CUSTOMER_COLUMNS,
                                  .cell_width = SEEDLING_CELL,
                                  .cell_height = SEEDLING_PERSON_HEIGHT},
};

/* ============================================================================
 * What stands for what
 * ========================================================================== */

seedling_picture seedling_art_tile(u32 tile) {
    return (seedling_picture){SEEDLING_SHEET_TILES, tile};
}

seedling_picture seedling_art_prop(seedling_prop prop) {
    return (seedling_picture){SEEDLING_SHEET_PROPS, prop};
}

static const seedling_plant_tiles ART_PLANTS[SEEDLING_PLANT_COUNT] = {
    [SEEDLING_PLANT_CARROT] = {SEEDLING_TILE_CARROT_SPROUT, SEEDLING_TILE_CARROT_HALF,
                               SEEDLING_TILE_CARROT_RIPE, SEEDLING_TILE_CARROT_DEAD,
                               SEEDLING_TILE_CARROT_SEEDS, SEEDLING_TILE_CARROT_PIECE},
    [SEEDLING_PLANT_TULIP] = {SEEDLING_TILE_TULIP_SPROUT, SEEDLING_TILE_TULIP_HALF,
                              SEEDLING_TILE_TULIP_RIPE, SEEDLING_TILE_TULIP_DEAD,
                              SEEDLING_TILE_TULIP_SEEDS, SEEDLING_TILE_TULIP_PIECE},
    [SEEDLING_PLANT_PUMPKIN] = {SEEDLING_TILE_PUMPKIN_SPROUT, SEEDLING_TILE_PUMPKIN_HALF,
                                SEEDLING_TILE_PUMPKIN_RIPE, SEEDLING_TILE_PUMPKIN_DEAD,
                                SEEDLING_TILE_PUMPKIN_SEEDS, SEEDLING_TILE_PUMPKIN_PIECE},
};

const seedling_plant_tiles *seedling_art_plant(seedling_plant plant) {
    RB_ASSERT(plant > SEEDLING_PLANT_NONE && plant < SEEDLING_PLANT_COUNT);
    return &ART_PLANTS[plant];
}

/* By level, from the first: a better one looks better. */
static const seedling_tile ART_TOOLS[SEEDLING_TOOL_COUNT][SEEDLING_TOOL_LEVEL_MAX] = {
    [SEEDLING_TOOL_CAN] = {SEEDLING_TILE_CAN, SEEDLING_TILE_CAN_BETTER, SEEDLING_TILE_CAN_BEST},
    [SEEDLING_TOOL_AXE] = {SEEDLING_TILE_AXE, SEEDLING_TILE_AXE_BETTER},
    [SEEDLING_TOOL_PICKAXE] = {SEEDLING_TILE_PICKAXE, SEEDLING_TILE_PICKAXE_BETTER},
    [SEEDLING_TOOL_SCYTHE] = {SEEDLING_TILE_SCYTHE},
};

seedling_picture seedling_art_tool(seedling_tool tool, u32 level) {
    RB_ASSERT(level <= seedling_tool_top_level(tool));
    return seedling_art_tile(level == 0 ? SEEDLING_TILE_HAND : ART_TOOLS[tool][level - 1]);
}

static const seedling_tile ART_BUILDINGS[SEEDLING_BUILDING_COUNT] = {
    [SEEDLING_BUILDING_SPRINKLER] = SEEDLING_TILE_SPRINKLER,
    [SEEDLING_BUILDING_WELL] = SEEDLING_TILE_WELL,
};

seedling_picture seedling_art_building(seedling_building building) {
    RB_ASSERT(seedling_is_building(building));
    return seedling_art_tile(ART_BUILDINGS[building]);
}

seedling_picture seedling_art_action(const seedling_state *state, seedling_action action) {
    if (action.type == SEEDLING_ACTION_PLANT) {
        return seedling_art_tile(ART_PLANTS[action.plant].seeds);
    }
    switch (action.type) {
    case SEEDLING_ACTION_HOE:
        return seedling_art_tile(SEEDLING_TILE_HOE);
    case SEEDLING_ACTION_WATER:
    case SEEDLING_ACTION_FILL:
        return seedling_art_tool(SEEDLING_TOOL_CAN, state->tools[SEEDLING_TOOL_CAN]);
    case SEEDLING_ACTION_CHOP:
        return seedling_art_tool(SEEDLING_TOOL_AXE, state->tools[SEEDLING_TOOL_AXE]);
    case SEEDLING_ACTION_BREAK:
        return seedling_art_tool(SEEDLING_TOOL_PICKAXE, state->tools[SEEDLING_TOOL_PICKAXE]);
    case SEEDLING_ACTION_MOW:
        return seedling_art_tool(SEEDLING_TOOL_SCYTHE, state->tools[SEEDLING_TOOL_SCYTHE]);
    case SEEDLING_ACTION_BUY:
        return seedling_art_tile(SEEDLING_TILE_SIGN);
    case SEEDLING_ACTION_BUILD:
        return seedling_art_building(action.building);
    case SEEDLING_ACTION_TAKE:
    case SEEDLING_ACTION_GATHER:
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_PLANT:
        break;
    }
    return seedling_art_tile(SEEDLING_TILE_HAND);
}

seedling_picture seedling_art_refusal(const seedling_state *state, seedling_refusal refusal,
                                      seedling_obstacle obstacle, seedling_plant plant) {
    RB_ASSERT(state != NULL && refusal != SEEDLING_REFUSAL_NONE);
    switch (refusal) {
    case SEEDLING_REFUSAL_TOOL: {
        seedling_clearing clearing = seedling_obstacle_clearing(obstacle);
        return seedling_art_tool(clearing.tool, seedling_next_tool_level(state, obstacle));
    }
    case SEEDLING_REFUSAL_WATER:
        return seedling_art_tile(SEEDLING_TILE_CAN_EMPTY);
    case SEEDLING_REFUSAL_FULL_CAN:
    case SEEDLING_REFUSAL_WATERED:
        return seedling_art_tool(SEEDLING_TOOL_CAN, state->tools[SEEDLING_TOOL_CAN]);
    case SEEDLING_REFUSAL_LAND:
        return seedling_art_tile(SEEDLING_TILE_HOE_CROSSED);
    case SEEDLING_REFUSAL_MONEY:
        return seedling_art_tile(SEEDLING_TILE_SIGN);
    case SEEDLING_REFUSAL_FAR_FROM_WATER:
        return seedling_art_building(SEEDLING_BUILDING_WELL);
    case SEEDLING_REFUSAL_SEEDS:
    case SEEDLING_REFUSAL_NONE:
    case SEEDLING_REFUSAL_COUNT:
        break;
    }
    return seedling_art_tile(seedling_art_plant(plant)->seeds);
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

rb_rect seedling_art_source(seedling_picture picture) {
    return picture.sheet == SEEDLING_SHEET_PROPS
               ? SEEDLING_PROPS[picture.cell].source
               : rb_sprite_sheet_cell_region(&ART_SHEETS[picture.sheet], picture.cell);
}

void seedling_art_draw_picture(const seedling_art *art, seedling_picture picture, f32 x, f32 y,
                               f32 scale, rb_color color, rb_renderer *renderer) {
    const rb_rect source = seedling_art_source(picture);
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {x, y, source.width * scale, source.height * scale},
                               .texture = art->sheets[picture.sheet],
                               .source = source,
                               .color = color});
}

/* In the farmer's cell: the hat begins there. */
#define ART_PORTRAIT_TOP 8.0f

void seedling_art_draw_portrait(const seedling_art *art, f32 x, f32 y, f32 scale,
                                rb_renderer *renderer) {
    rb_rect source =
        seedling_art_source((seedling_picture){SEEDLING_SHEET_FARMER, SEEDLING_FARMER_CELL_DOWN});
    source.y += ART_PORTRAIT_TOP;
    source.height = SEEDLING_CELL;
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {x, y, source.width * scale, source.height * scale},
                               .texture = art->sheets[SEEDLING_SHEET_FARMER],
                               .source = source,
                               .color = seedling_art_white(1.0f)});
}

rb_color seedling_art_white(f32 alpha) {
    return rb_color_srgb(1.0f, 1.0f, 1.0f, alpha);
}

void seedling_art_draw_piece(const seedling_art *art, seedling_piece piece, rb_rect rect, f32 scale,
                             rb_renderer *renderer) {
    const seedling_piece_region *region = &SEEDLING_PIECES[piece];
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = rect,
                                                   .texture = art->pieces,
                                                   .source = region->source,
                                                   .slice = region->slice,
                                                   .slice_scale = scale,
                                                   .color = seedling_art_white(1.0f)});
}

void seedling_art_draw_piece_at(const seedling_art *art, seedling_piece piece, rb_vec2 middle,
                                f32 scale, rb_renderer *renderer) {
    const rb_rect source = SEEDLING_PIECES[piece].source;
    const rb_vec2 size = {source.width * scale, source.height * scale};
    seedling_art_draw_piece(
        art, piece, (rb_rect){middle.x - size.x * 0.5f, middle.y - size.y * 0.5f, size.x, size.y},
        1.0f, renderer);
}

void seedling_art_draw_coin(const seedling_art *art, rb_vec2 middle, f32 scale,
                            rb_renderer *renderer) {
    seedling_art_draw_piece_at(art, SEEDLING_PIECE_COIN, middle, scale, renderer);
}

/* In units. */
#define ART_BUBBLE_BORDER 1.0f
#define ART_BUBBLE_GAP    4.0f

rb_rect seedling_art_draw_bubble(const seedling_art *art, rb_vec2 point, bool below, rb_vec2 size,
                                 f32 unit, rb_renderer *renderer) {
    const f32 gap = ART_BUBBLE_GAP * unit;
    const f32 border = ART_BUBBLE_BORDER * unit;
    rb_rect box = {point.x - size.x * 0.5f, below ? point.y + gap : point.y - gap - size.y, size.x,
                   size.y};
    /* The tail's base covers the box's outline there: the two are one shape. */
    seedling_piece piece = below ? SEEDLING_PIECE_BUBBLE_TAIL_UP : SEEDLING_PIECE_BUBBLE_TAIL_DOWN;
    const rb_rect  source = SEEDLING_PIECES[piece].source;
    rb_vec2        tail = {source.width * unit, source.height * unit};
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, unit, renderer);
    seedling_art_draw_piece(
        art, piece,
        (rb_rect){box.x + floorf((box.width - tail.x) * 0.5f), /* on a whole pixel */
                  below ? box.y + border - tail.y : box.y + box.height - border, tail.x, tail.y},
        unit, renderer);
    return box;
}

const rb_font *seedling_art_load_font(rb_assets *assets) {
    return rb_assets_load_font(
        assets, RB_STRING("images/font.png"),
        &(rb_asset_font_desc){.characters = RB_STRING(SEEDLING_FONT_CHARACTERS),
                              .baseline = SEEDLING_FONT_BASELINE,
                              .space_width = SEEDLING_FONT_SPACE,
                              .spacing = SEEDLING_FONT_SPACING,
                              .line_gap = SEEDLING_FONT_LINE_GAP});
}

rb_text_style seedling_art_text_style(const seedling_art *art, f32 unit, bool faded) {
    rb_font_metrics metrics = rb_font_get_metrics(art->font);
    return (rb_text_style){.font = art->font,
                           .size = (metrics.ascent + metrics.descent) * unit,
                           .color = faded ? SEEDLING_INK_FADED : SEEDLING_INK,
                           .align_y = RB_TEXT_ALIGN_MIDDLE};
}
