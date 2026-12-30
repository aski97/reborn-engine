/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The pictures of Seedling's sheets, by name, where those of a size of their own are in their
 * image, the measures and colors of the font. Written by art/build.py: change the art, not this.
 */
#ifndef SEEDLING_SHEETS_H
#define SEEDLING_SHEETS_H

#include <reborn/core/color.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>

/*
 * images/tiles.png: cells of 16x16. After a soil's first, which stands alone, those joined with
 * the hoed cells around: up 1, right 2, down 4, left 8, added up. After a living plant or the
 * weeds, the same leaning in the wind. From SEEDLING_TILE_PROPS, a sign in the map for each
 * seedling_prop, never drawn by the game. After those with a name, the map's ground, the pond in
 * its frames.
 */
#define SEEDLING_TILE_COLUMNS 16
typedef enum seedling_tile {
    SEEDLING_TILE_CARROT_SPROUT = 0,
    SEEDLING_TILE_CARROT_HALF = 2,
    SEEDLING_TILE_CARROT_RIPE = 4,
    SEEDLING_TILE_CARROT_DEAD = 6,
    SEEDLING_TILE_TULIP_SPROUT = 7,
    SEEDLING_TILE_TULIP_HALF = 9,
    SEEDLING_TILE_TULIP_RIPE = 11,
    SEEDLING_TILE_TULIP_DEAD = 13,
    SEEDLING_TILE_PUMPKIN_SPROUT = 14,
    SEEDLING_TILE_PUMPKIN_HALF = 16,
    SEEDLING_TILE_PUMPKIN_RIPE = 18,
    SEEDLING_TILE_PUMPKIN_DEAD = 20,
    SEEDLING_TILE_SPROUT_DEAD = 21,
    SEEDLING_TILE_WEEDS = 22,
    SEEDLING_TILE_STONE = 24,
    SEEDLING_TILE_BOULDER = 25,
    SEEDLING_TILE_TRUNK = 26,
    SEEDLING_TILE_BRAMBLES = 27,
    SEEDLING_TILE_WILD_SEEDS = 28,
    SEEDLING_TILE_DROP = 29,
    SEEDLING_TILE_HAND = 30,
    SEEDLING_TILE_HOE = 31,
    SEEDLING_TILE_HOE_CROSSED = 32,
    SEEDLING_TILE_AXE = 33,
    SEEDLING_TILE_AXE_BETTER = 34,
    SEEDLING_TILE_PICKAXE = 35,
    SEEDLING_TILE_PICKAXE_BETTER = 36,
    SEEDLING_TILE_SCYTHE = 37,
    SEEDLING_TILE_CAN = 38,
    SEEDLING_TILE_CAN_TILTED = 39,
    SEEDLING_TILE_CAN_EMPTY = 40,
    SEEDLING_TILE_CAN_BETTER = 41,
    SEEDLING_TILE_CAN_BETTER_TILTED = 42,
    SEEDLING_TILE_CAN_BEST = 43,
    SEEDLING_TILE_CAN_BEST_TILTED = 44,
    SEEDLING_TILE_POURING_1 = 45,
    SEEDLING_TILE_POURING_2 = 46,
    SEEDLING_TILE_SPRINKLER = 47,
    SEEDLING_TILE_SPRINKLER_ON = 48,
    SEEDLING_TILE_WELL = 49,
    SEEDLING_TILE_SIGN = 50,
    SEEDLING_TILE_STALL_SIGN = 51,
    SEEDLING_TILE_CARROT_PIECE = 52,
    SEEDLING_TILE_TULIP_PIECE = 53,
    SEEDLING_TILE_PUMPKIN_PIECE = 54,
    SEEDLING_TILE_CARROT_SEEDS = 55,
    SEEDLING_TILE_TULIP_SEEDS = 56,
    SEEDLING_TILE_PUMPKIN_SEEDS = 57,
    SEEDLING_TILE_SOIL_DRY = 58,
    SEEDLING_TILE_SOIL_WET = 74,
    SEEDLING_TILE_FENCE_TOP_LEFT = 90,
    SEEDLING_TILE_FENCE_TOP = 91,
    SEEDLING_TILE_FENCE_TOP_RIGHT = 92,
    SEEDLING_TILE_FENCE_LEFT = 93,
    SEEDLING_TILE_FENCE_RIGHT = 94,
    SEEDLING_TILE_FENCE_BOTTOM_LEFT = 95,
    SEEDLING_TILE_FENCE_BOTTOM = 96,
    SEEDLING_TILE_FENCE_BOTTOM_RIGHT = 97,
    SEEDLING_TILE_SOLID = 98,
    SEEDLING_TILE_PROPS = 99,
    SEEDLING_TILE_COUNT = 231,
} seedling_tile;

/*
 * images/farmer.png: cells of 16x32. After each way standing: its two steps, the arms
 * raised, the blow struck.
 */
#define SEEDLING_PERSON_HEIGHT  32.0f
#define SEEDLING_FARMER_COLUMNS 5
typedef enum seedling_farmer_cell {
    SEEDLING_FARMER_CELL_DOWN = 0,
    SEEDLING_FARMER_CELL_DOWN_STEP_1 = 1,
    SEEDLING_FARMER_CELL_DOWN_STEP_2 = 2,
    SEEDLING_FARMER_CELL_DOWN_RAISED = 3,
    SEEDLING_FARMER_CELL_DOWN_STRUCK = 4,
    SEEDLING_FARMER_CELL_UP = 5,
    SEEDLING_FARMER_CELL_UP_STEP_1 = 6,
    SEEDLING_FARMER_CELL_UP_STEP_2 = 7,
    SEEDLING_FARMER_CELL_UP_RAISED = 8,
    SEEDLING_FARMER_CELL_UP_STRUCK = 9,
    SEEDLING_FARMER_CELL_RIGHT = 10,
    SEEDLING_FARMER_CELL_RIGHT_STEP_1 = 11,
    SEEDLING_FARMER_CELL_RIGHT_STEP_2 = 12,
    SEEDLING_FARMER_CELL_RIGHT_RAISED = 13,
    SEEDLING_FARMER_CELL_RIGHT_STRUCK = 14,
    SEEDLING_FARMER_CELL_COUNT = 15,
} seedling_farmer_cell;

/*
 * images/customers.png: as large. A row for each, who walks to the right: standing, the two steps,
 * from the back.
 */
#define SEEDLING_CUSTOMER_COLUMNS 4
typedef enum seedling_customer_cell {
    SEEDLING_CUSTOMER_CELL_ELDER = 0,
    SEEDLING_CUSTOMER_CELL_ELDER_STEP_1 = 1,
    SEEDLING_CUSTOMER_CELL_ELDER_STEP_2 = 2,
    SEEDLING_CUSTOMER_CELL_ELDER_BACK = 3,
    SEEDLING_CUSTOMER_CELL_WORKER = 4,
    SEEDLING_CUSTOMER_CELL_WORKER_STEP_1 = 5,
    SEEDLING_CUSTOMER_CELL_WORKER_STEP_2 = 6,
    SEEDLING_CUSTOMER_CELL_WORKER_BACK = 7,
    SEEDLING_CUSTOMER_CELL_GIRL = 8,
    SEEDLING_CUSTOMER_CELL_GIRL_STEP_1 = 9,
    SEEDLING_CUSTOMER_CELL_GIRL_STEP_2 = 10,
    SEEDLING_CUSTOMER_CELL_GIRL_BACK = 11,
    SEEDLING_CUSTOMER_CELL_TRAVELER = 12,
    SEEDLING_CUSTOMER_CELL_TRAVELER_STEP_1 = 13,
    SEEDLING_CUSTOMER_CELL_TRAVELER_STEP_2 = 14,
    SEEDLING_CUSTOMER_CELL_TRAVELER_BACK = 15,
    SEEDLING_CUSTOMER_CELL_COUNT = 16,
} seedling_customer_cell;

/* images/props.png: what stands on a cell and may be larger, an atlas. */
typedef enum seedling_prop {
    SEEDLING_PROP_TREE_1 = 0,
    SEEDLING_PROP_TREE_2 = 1,
    SEEDLING_PROP_PINE = 2,
    SEEDLING_PROP_BUSH = 3,
    SEEDLING_PROP_HEDGE = 4,
    SEEDLING_PROP_STALL = 5,
    SEEDLING_PROP_WELL = 6,
    SEEDLING_PROP_BARN = 7,
    SEEDLING_PROP_CRATE = 8,
    SEEDLING_PROP_HAY = 9,
    SEEDLING_PROP_BARREL = 10,
    SEEDLING_PROP_ROCKS = 11,
    SEEDLING_PROP_MUSHROOMS = 12,
    SEEDLING_PROP_STALL_CLOSED = 13,
    SEEDLING_PROP_SHOP = 14,
    SEEDLING_PROP_SIGNPOST = 15,
    SEEDLING_PROP_SIGNPOST_LEFT = 16,
    SEEDLING_PROP_EASEL = 17,
    SEEDLING_PROP_STALL_ABANDONED = 18,
    SEEDLING_PROP_COUNT = 19,
} seedling_prop;

typedef struct seedling_prop_region {
    rb_rect source;
    rb_vec2 foot; /* from its top left, what goes to the middle of its cell's bottom edge */
} seedling_prop_region;

static const seedling_prop_region SEEDLING_PROPS[SEEDLING_PROP_COUNT] = {
    [SEEDLING_PROP_TREE_1] = {{23.0f, 128.0f, 22.0f, 32.0f}, {11.0f, 31.0f}},
    [SEEDLING_PROP_TREE_2] = {{0.0f, 128.0f, 23.0f, 32.0f}, {11.0f, 31.0f}},
    [SEEDLING_PROP_PINE] = {{104.0f, 75.0f, 24.0f, 36.0f}, {12.0f, 35.0f}},
    [SEEDLING_PROP_BUSH] = {{0.0f, 160.0f, 24.0f, 16.0f}, {12.0f, 15.0f}},
    [SEEDLING_PROP_HEDGE] = {{125.0f, 128.0f, 23.0f, 17.0f}, {11.0f, 16.0f}},
    [SEEDLING_PROP_STALL] = {{104.0f, 0.0f, 52.0f, 53.0f}, {26.0f, 52.0f}},
    [SEEDLING_PROP_WELL] = {{128.0f, 75.0f, 24.0f, 35.0f}, {12.0f, 34.0f}},
    [SEEDLING_PROP_BARN] = {{0.0f, 0.0f, 54.0f, 75.0f}, {27.0f, 74.0f}},
    [SEEDLING_PROP_CRATE] = {{24.0f, 160.0f, 16.0f, 16.0f}, {8.0f, 15.0f}},
    [SEEDLING_PROP_HAY] = {{40.0f, 160.0f, 16.0f, 16.0f}, {8.0f, 15.0f}},
    [SEEDLING_PROP_BARREL] = {{111.0f, 128.0f, 14.0f, 19.0f}, {7.0f, 18.0f}},
    [SEEDLING_PROP_ROCKS] = {{72.0f, 160.0f, 18.0f, 12.0f}, {9.0f, 11.0f}},
    [SEEDLING_PROP_MUSHROOMS] = {{56.0f, 160.0f, 16.0f, 13.0f}, {8.0f, 12.0f}},
    [SEEDLING_PROP_STALL_CLOSED] = {{0.0f, 75.0f, 52.0f, 53.0f}, {26.0f, 52.0f}},
    [SEEDLING_PROP_SHOP] = {{54.0f, 0.0f, 50.0f, 57.0f}, {25.0f, 56.0f}},
    [SEEDLING_PROP_SIGNPOST] = {{45.0f, 128.0f, 25.0f, 26.0f}, {11.0f, 26.0f}},
    [SEEDLING_PROP_SIGNPOST_LEFT] = {{70.0f, 128.0f, 25.0f, 26.0f}, {14.0f, 26.0f}},
    [SEEDLING_PROP_EASEL] = {{95.0f, 128.0f, 16.0f, 20.0f}, {8.0f, 20.0f}},
    [SEEDLING_PROP_STALL_ABANDONED] = {{52.0f, 75.0f, 52.0f, 53.0f}, {26.0f, 52.0f}},
};

/* How far the largest go out of the cell they stand on. */
#define SEEDLING_PROP_ASIDE 19.0f
#define SEEDLING_PROP_ABOVE 58.0f
#define SEEDLING_PROP_BELOW 1.0f

/* images/font.png, for rb_assets_load_font. */
#define SEEDLING_FONT_CHARACTERS RB_FONT_ASCII "àèéìòùÀÈÉÌÒÙ"
#define SEEDLING_FONT_BASELINE   8
#define SEEDLING_FONT_SPACE      3
#define SEEDLING_FONT_SPACING    1
#define SEEDLING_FONT_LINE_GAP   1

/* The letters on paper; faded, for what cannot be had now. */
#define SEEDLING_INK       rb_color_srgb(0.290f, 0.184f, 0.227f, 1.0f)
#define SEEDLING_INK_FADED rb_color_srgb(0.576f, 0.353f, 0.224f, 1.0f)

/*
 * images/interface.png: panels, buttons, bars, coins, the title's letters and what crosses the
 * garden behind them, an atlas: each of a size of its own.
 */
typedef enum seedling_piece {
    SEEDLING_PIECE_PANEL_PAPER = 0,
    SEEDLING_PIECE_PANEL_WOOD = 1,
    SEEDLING_PIECE_TITLE_BOARD = 2,
    SEEDLING_PIECE_BUTTON_IDLE = 3,
    SEEDLING_PIECE_BUTTON_FOCUSED = 4,
    SEEDLING_PIECE_BUTTON_HELD = 5,
    SEEDLING_PIECE_BUTTON_DISABLED = 6,
    SEEDLING_PIECE_TAB = 7,
    SEEDLING_PIECE_TAB_SHOWN = 8,
    SEEDLING_PIECE_TAB_FOCUSED = 9,
    SEEDLING_PIECE_TAB_LINE = 10,
    SEEDLING_PIECE_ROW_FOCUSED = 11,
    SEEDLING_PIECE_ROW_HELD = 12,
    SEEDLING_PIECE_SLOT = 13,
    SEEDLING_PIECE_SIGN_BOARD = 14,
    SEEDLING_PIECE_SIGN_POST = 15,
    SEEDLING_PIECE_COIN = 16,
    SEEDLING_PIECE_SAVED = 17,
    SEEDLING_PIECE_CHECK_BOX = 18,
    SEEDLING_PIECE_CHECK_BOX_TICKED = 19,
    SEEDLING_PIECE_BAR = 20,
    SEEDLING_PIECE_BAR_DONE = 21,
    SEEDLING_PIECE_BUBBLE_TAIL_DOWN = 22,
    SEEDLING_PIECE_BUBBLE_TAIL_UP = 23,
    SEEDLING_PIECE_LETTER_S = 24,
    SEEDLING_PIECE_LETTER_E = 25,
    SEEDLING_PIECE_LETTER_D = 26,
    SEEDLING_PIECE_LETTER_L = 27,
    SEEDLING_PIECE_LETTER_I = 28,
    SEEDLING_PIECE_LETTER_N = 29,
    SEEDLING_PIECE_LETTER_G = 30,
    SEEDLING_PIECE_LETTER_BED = 31,
    SEEDLING_PIECE_LETTER_SPROUT = 32,
    SEEDLING_PIECE_BUTTERFLY_OPEN = 33,
    SEEDLING_PIECE_BUTTERFLY_CLOSED = 34,
    SEEDLING_PIECE_CLOUD_1 = 35,
    SEEDLING_PIECE_CLOUD_2 = 36,
    SEEDLING_PIECE_COUNT = 37,
} seedling_piece;

/* Where a piece is in the image, and where a frame is cut in nine to be drawn at any size. */
typedef struct seedling_piece_region {
    rb_rect         source;
    rb_sprite_slice slice; /* all 0: no cuts, stretched whole */
} seedling_piece_region;

static const seedling_piece_region SEEDLING_PIECES[SEEDLING_PIECE_COUNT] = {
    [SEEDLING_PIECE_PANEL_PAPER] = {{93.0f, 135.0f, 7.0f, 7.0f}, {3.0f, 3.0f, 3.0f, 3.0f}},
    [SEEDLING_PIECE_PANEL_WOOD] = {{66.0f, 100.0f, 21.0f, 21.0f}, {10.0f, 10.0f, 10.0f, 10.0f}},
    [SEEDLING_PIECE_TITLE_BOARD] = {{34.0f, 135.0f, 11.0f, 10.0f}, {5.0f, 5.0f, 5.0f, 4.0f}},
    [SEEDLING_PIECE_BUTTON_IDLE] = {{100.0f, 135.0f, 5.0f, 7.0f}, {2.0f, 3.0f, 2.0f, 3.0f}},
    [SEEDLING_PIECE_BUTTON_FOCUSED] = {{105.0f, 135.0f, 5.0f, 7.0f}, {2.0f, 3.0f, 2.0f, 3.0f}},
    [SEEDLING_PIECE_BUTTON_HELD] = {{110.0f, 135.0f, 5.0f, 7.0f}, {2.0f, 3.0f, 2.0f, 3.0f}},
    [SEEDLING_PIECE_BUTTON_DISABLED] = {{115.0f, 135.0f, 5.0f, 7.0f}, {2.0f, 3.0f, 2.0f, 3.0f}},
    [SEEDLING_PIECE_TAB] = {{125.0f, 135.0f, 5.0f, 5.0f}, {2.0f, 3.0f, 2.0f, 1.0f}},
    [SEEDLING_PIECE_TAB_SHOWN] = {{0.0f, 147.0f, 5.0f, 5.0f}, {2.0f, 3.0f, 2.0f, 1.0f}},
    [SEEDLING_PIECE_TAB_FOCUSED] = {{5.0f, 147.0f, 5.0f, 5.0f}, {2.0f, 3.0f, 2.0f, 1.0f}},
    [SEEDLING_PIECE_TAB_LINE] = {{45.0f, 147.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_ROW_FOCUSED] = {{10.0f, 147.0f, 5.0f, 5.0f}, {2.0f, 2.0f, 2.0f, 2.0f}},
    [SEEDLING_PIECE_ROW_HELD] = {{15.0f, 147.0f, 5.0f, 5.0f}, {2.0f, 2.0f, 2.0f, 2.0f}},
    [SEEDLING_PIECE_SLOT] = {{20.0f, 147.0f, 5.0f, 5.0f}, {2.0f, 2.0f, 2.0f, 2.0f}},
    [SEEDLING_PIECE_SIGN_BOARD] = {{120.0f, 135.0f, 5.0f, 7.0f}, {2.0f, 2.0f, 2.0f, 3.0f}},
    [SEEDLING_PIECE_SIGN_POST] = {{30.0f, 135.0f, 4.0f, 11.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_COIN] = {{45.0f, 135.0f, 10.0f, 10.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_SAVED] = {{0.0f, 135.0f, 12.0f, 12.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_CHECK_BOX] = {{55.0f, 135.0f, 10.0f, 10.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_CHECK_BOX_TICKED] = {{65.0f, 135.0f, 10.0f, 10.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_BAR] = {{41.0f, 147.0f, 3.0f, 3.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
    [SEEDLING_PIECE_BAR_DONE] = {{44.0f, 147.0f, 1.0f, 3.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_BUBBLE_TAIL_DOWN] = {{25.0f, 147.0f, 8.0f, 4.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_BUBBLE_TAIL_UP] = {{33.0f, 147.0f, 8.0f, 4.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_LETTER_S] = {{104.0f, 56.0f, 15.0f, 22.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_LETTER_E] = {{0.0f, 100.0f, 15.0f, 22.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_LETTER_D] = {{15.0f, 100.0f, 15.0f, 22.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_LETTER_L] = {{30.0f, 100.0f, 15.0f, 22.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_LETTER_I] = {{60.0f, 100.0f, 6.0f, 22.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_LETTER_N] = {{88.0f, 56.0f, 16.0f, 22.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_LETTER_G] = {{45.0f, 100.0f, 15.0f, 22.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_LETTER_BED] = {{0.0f, 122.0f, 130.0f, 13.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_LETTER_SPROUT] = {{12.0f, 135.0f, 18.0f, 11.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_BUTTERFLY_OPEN] = {{75.0f, 135.0f, 9.0f, 8.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_BUTTERFLY_CLOSED] = {{84.0f, 135.0f, 9.0f, 8.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_CLOUD_1] = {{0.0f, 0.0f, 120.0f, 56.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
    [SEEDLING_PIECE_CLOUD_2] = {{0.0f, 56.0f, 88.0f, 44.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
};

#endif /* SEEDLING_SHEETS_H */
