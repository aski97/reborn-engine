/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sprite sheets: one texture holding many images of the same size, in a grid. Its
 * cells are counted from 0, left to right, then the rows down.
 *
 *   static const rb_sprite_sheet SHEET = {.columns = 12, .cell_width = 16, .cell_height = 16};
 *   rb_renderer_draw_sprite(renderer,
 *                           &(rb_sprite){.rect = {x, y, 16, 16},
 *                                        .texture = texture,
 *                                        .source = rb_sprite_sheet_cell_region(&SHEET, 6),
 *                                        .color = white});
 *
 * Which cell shows at a time: reborn/renderer/animation.h. Pure, callable from
 * any thread.
 */
#ifndef RB_RENDERER_SPRITE_SHEET_H
#define RB_RENDERER_SPRITE_SHEET_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>

/** How a sheet is cut: cells side by side from the texture's top-left corner, no space between. */
typedef struct rb_sprite_sheet {
    u32 columns;    /* cells in a row, above 0 (RB_ASSERT) */
    f32 cell_width; /* in the texture's pixels */
    f32 cell_height;
} rb_sprite_sheet;

/**
 * The region of the texture a cell covers, for rb_sprite.source.
 *
 * @param cell one past the last row lands outside the texture: the sheet does
 *     not know how many rows it has
 */
RB_API rb_rect rb_sprite_sheet_cell_region(const rb_sprite_sheet *sheet, u32 cell);

#endif /* RB_RENDERER_SPRITE_SHEET_H */
