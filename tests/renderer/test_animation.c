/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Animations: which cell shows at a time. */
#include "rb_test.h"

#include <reborn/renderer/animation.h>

#include <math.h>

/* A quarter of a second a cell, exact as a float: the changes are tested where they fall. */
static const u32          WALK_CELLS[] = {6, 7, 6, 8};
static const rb_animation WALK = {
    .cells = WALK_CELLS, .cell_count = RB_ARRAY_COUNT(WALK_CELLS), .cell_time = 0.25f};

RB_TEST(animation, each_cell_shows_for_its_time_in_order) {
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, 0.0f), 6);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, 0.24f), 6);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, 0.25f), 7);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, 0.5f), 6);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, 0.75f), 8);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, 0.99f), 8);
}

RB_TEST(animation, it_starts_over_at_the_end) {
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, 1.0f), 6);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, 1.25f), 7);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, 100.75f), 8);
}

RB_TEST(animation, before_the_start_it_goes_on_backward) {
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, -0.1f), 8);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, -0.75f), 7);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&WALK, -1.0f), 6);
}

/* Beyond what an integer holds, or no number at all: a cell of the animation, never past it. */
RB_TEST(animation, any_time_gives_a_cell_of_its_own) {
    const f32 times[] = {1e30f, -1e30f, INFINITY, -INFINITY, NAN};
    for (usize i = 0; i < RB_ARRAY_COUNT(times); ++i) {
        u32 cell = rb_animation_cell_at(&WALK, times[i]);
        RB_EXPECT(cell >= 6 && cell <= 8);
    }
}

RB_TEST(animation, one_cell_always_shows) {
    const u32          cell = 42;
    const rb_animation still = {.cells = &cell, .cell_count = 1, .cell_time = 0.1f};
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&still, 0.0f), 42);
    RB_EXPECT_EQ_UINT(rb_animation_cell_at(&still, 12.34f), 42);
}
