/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Sprite sheets: from a cell's number to its place in the grid. */
#include <reborn/renderer/sprite_sheet.h>

#include <reborn/core/assert.h>

rb_rect rb_sprite_sheet_cell_region(const rb_sprite_sheet *sheet, u32 cell) {
    RB_ASSERT(sheet != NULL);
    RB_ASSERT(sheet->columns > 0);
    return (rb_rect){(f32)(cell % sheet->columns) * sheet->cell_width,
                     (f32)(cell / sheet->columns) * sheet->cell_height, sheet->cell_width,
                     sheet->cell_height};
}
