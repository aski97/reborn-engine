/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Sprite sheets: where a cell is in the texture. */
#include "rb_test.h"

#include <reborn/renderer/sprite_sheet.h>

/* Cells wider than tall, so that a swap of the two sides shows. */
static const rb_sprite_sheet SHEET = {.columns = 12, .cell_width = 16.0f, .cell_height = 8.0f};

RB_TEST(sprite_sheet, cells_go_along_a_row_then_down) {
    static const struct {
        u32 cell;
        f32 x;
        f32 y;
    } cases[] = {{0, 0.0f, 0.0f},
                 {8, 128.0f, 0.0f},
                 {11, 176.0f, 0.0f},
                 {12, 0.0f, 8.0f},
                 {37, 16.0f, 24.0f}};
    for (usize i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        rb_rect region = rb_sprite_sheet_cell_region(&SHEET, cases[i].cell);
        RB_EXPECT_RECT_NEAR(region, cases[i].x, cases[i].y, 16.0f, 8.0f, 0.0f);
    }
}

RB_TEST(sprite_sheet, one_column_goes_straight_down) {
    rb_sprite_sheet strip = {.columns = 1, .cell_width = 4.0f, .cell_height = 4.0f};
    RB_EXPECT_RECT_NEAR(rb_sprite_sheet_cell_region(&strip, 3), 0.0f, 12.0f, 4.0f, 4.0f, 0.0f);
}
