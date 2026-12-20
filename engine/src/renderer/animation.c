/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Animations: from a time to the cell that shows. */
#include <reborn/renderer/animation.h>

#include <reborn/core/assert.h>

#include <math.h>

u32 rb_animation_cell_at(const rb_animation *animation, f32 time) {
    RB_ASSERT(animation != NULL);
    RB_ASSERT(animation->cells != NULL && animation->cell_count > 0);
    RB_ASSERT(animation->cell_time > 0.0f);
    /* Wrapped while still a float: a long time would not fit an integer. */
    f32 count = (f32)animation->cell_count;
    f32 position = fmodf(floorf(time / animation->cell_time), count);
    if (position < 0.0f) {
        position += count;
    }
    /* Asked this way round, a time that is not finite gives the first cell. */
    return animation->cells[position > 0.0f ? (u32)position : 0];
}
