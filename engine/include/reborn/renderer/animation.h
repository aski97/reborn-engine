/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Animations: cells of a sprite sheet (reborn/renderer/sprite_sheet.h) shown one
 * after the other.
 *
 *   static const u32          WALK_CELLS[] = {6, 7, 6, 8};
 *   static const rb_animation WALK = {
 *       .cells = WALK_CELLS, .cell_count = RB_ARRAY_COUNT(WALK_CELLS), .cell_time = 0.15f};
 *   ...
 *   walk_time = walking ? walk_time + dt : 0.0f;              // in update
 *   u32 cell = rb_animation_cell_at(&WALK, walk_time);       // in render
 *
 * An animation is only its description: the game keeps the time, so one serves
 * any number of characters, each at its own point. Pure, callable from any
 * thread.
 */
#ifndef RB_RENDERER_ANIMATION_H
#define RB_RENDERER_ANIMATION_H

#include <reborn/core/defines.h>

/** A sequence of cells that starts over when it ends. */
typedef struct rb_animation {
    const u32 *cells;      /* in the order they show, repeated at will; not copied */
    u32        cell_count; /* above 0 (RB_ASSERT) */
    f32        cell_time;  /* seconds each cell stays, above 0 (RB_ASSERT) */
} rb_animation;

/**
 * The cell that shows `time` seconds after the start. Before the start the
 * sequence goes on backward, as if it had always been running.
 */
RB_API u32 rb_animation_cell_at(const rb_animation *animation, f32 time);

#endif /* RB_RENDERER_ANIMATION_H */
