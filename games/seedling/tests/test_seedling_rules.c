/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's rules: how the farmer walks and what stops it, on small gardens drawn as text. */
#include "rb_test.h"

#include <string.h>

#include "seedling_rules.h"

#define DT (1.0f / 60.0f)

/* The tests' own, so that tuning the game does not change what they expect. */
static const seedling_tuning TUNING = {.walk_speed = 72.0f};

#define EXPECT_AT(state, ex, ey) RB_EXPECT_VEC2_NEAR((state).farmer.position, ex, ey, 1e-3)

/* `#` is solid; every row as long as the first. */
static seedling_ground garden(const char *const *rows, u32 count) {
    seedling_ground ground = {.width = (u32)strlen(rows[0]), .height = count};
    for (u32 y = 0; y < count; ++y) {
        for (u32 x = 0; x < ground.width; ++x) {
            ground.solid[y * ground.width + x] = rows[y][x] == '#';
        }
    }
    return ground;
}

/* The farmer at `start` in a garden of 6x5 cells, 96x80 units, with a wall on column 3. */
static seedling_state walled(rb_vec2 start) {
    static const char *const ROWS[] = {"......", "...#..", "...#..", "...#..", "......"};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    seedling_state           state;
    seedling_start(&state, &TUNING, &ground, start);
    return state;
}

static void walk(seedling_state *state, f32 x, f32 y, u32 steps) {
    seedling_controls controls = {.walk = {x, y}};
    for (u32 i = 0; i < steps; ++i) {
        seedling_step(state, &controls, DT);
    }
}

/* ============================================================================
 * Walking
 * ========================================================================== */

/* 72 units a second: 1.2 a step. */
RB_TEST(seedling_rules, a_step_walks_at_the_same_speed_in_every_direction) {
    seedling_state state = walled((rb_vec2){20.0f, 40.0f});
    walk(&state, 1.0f, 0.0f, 1);
    EXPECT_AT(state, 21.2f, 40.0f);
    state = walled((rb_vec2){20.0f, 40.0f});
    walk(&state, 1.0f, -1.0f, 1);
    f32 side = 1.2f * 0.707107f;
    EXPECT_AT(state, 20.0f + side, 40.0f - side);
}

/* A direction shorter than 1, a stick half way, walks slower. */
RB_TEST(seedling_rules, a_short_direction_walks_slower) {
    seedling_state state = walled((rb_vec2){20.0f, 40.0f});
    walk(&state, 0.5f, 0.0f, 1);
    EXPECT_AT(state, 20.6f, 40.0f);
}

RB_TEST(seedling_rules, the_walk_has_a_time_until_it_ends) {
    seedling_state state = walled((rb_vec2){20.0f, 40.0f});
    RB_EXPECT_NEAR(state.farmer.walk_time, 0.0f, 0.0f);
    walk(&state, 0.0f, 1.0f, 3);
    RB_EXPECT_NEAR(state.farmer.walk_time, 3.0f * DT, 1e-6f);
    walk(&state, 0.0f, 0.0f, 1);
    RB_EXPECT_NEAR(state.farmer.walk_time, 0.0f, 0.0f);
}

RB_TEST(seedling_rules, the_farmer_faces_where_it_walks) {
    seedling_state state = walled((rb_vec2){20.0f, 40.0f});
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_DOWN);
    walk(&state, 1.0f, 0.0f, 1);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_RIGHT);
    /* Up as well: it was walking right, and still is. */
    walk(&state, 1.0f, -1.0f, 1);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_RIGHT);
    walk(&state, 0.0f, -1.0f, 1);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_UP);
    walk(&state, -1.0f, -1.0f, 1);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_UP);
    walk(&state, -1.0f, 1.0f, 1);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_LEFT);
    /* Standing, it goes on facing there. */
    walk(&state, 0.0f, 0.0f, 1);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_LEFT);
}

/* ============================================================================
 * What is solid
 * ========================================================================== */

/* The wall covers x from 48 to 64: the feet, 10 wide, stop at its edge from both sides. */
RB_TEST(seedling_rules, a_wall_stops_the_feet_at_its_edge) {
    seedling_state state = walled((rb_vec2){20.0f, 40.0f});
    walk(&state, 1.0f, 0.0f, 60);
    EXPECT_AT(state, 43.0f, 40.0f);
    RB_EXPECT_NEAR(state.farmer.walk_time, 0.0f, 0.0f);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_RIGHT);
    state = walled((rb_vec2){84.0f, 40.0f});
    walk(&state, -1.0f, 0.0f, 60);
    EXPECT_AT(state, 69.0f, 40.0f);
}

/* From above and below: its ends are at y 16 and 64, the feet 6 high. */
RB_TEST(seedling_rules, a_wall_stops_the_feet_above_and_below_it) {
    seedling_state state = walled((rb_vec2){56.0f, 5.0f});
    walk(&state, 0.0f, 1.0f, 60);
    EXPECT_AT(state, 56.0f, 13.0f);
    state = walled((rb_vec2){56.0f, 75.0f});
    walk(&state, 0.0f, -1.0f, 60);
    EXPECT_AT(state, 56.0f, 67.0f);
}

/* Into the wall and up: the part along the wall is not lost. */
RB_TEST(seedling_rules, the_farmer_slides_along_a_wall) {
    seedling_state state = walled((rb_vec2){43.0f, 50.0f});
    walk(&state, 1.0f, -1.0f, 10);
    EXPECT_AT(state, 43.0f, 50.0f - 10.0f * 1.2f * 0.707107f);
    RB_EXPECT(state.farmer.walk_time > 0.0f);
}

/* Held against it for a long time, at a height that is no round number. */
RB_TEST(seedling_rules, a_wall_holds_however_long_it_is_pushed) {
    seedling_state state = walled((rb_vec2){20.3f, 33.37f});
    walk(&state, 1.0f, 0.0f, 600);
    EXPECT_AT(state, 43.0f, 33.37f);
    walk(&state, 1.0f, 0.13f, 20);
    RB_EXPECT_NEAR(state.farmer.position.x, 43.0f, 0.0f);
}

/* The gap is from x 16 to 32, the farmer 2 units off its middle. */
RB_TEST(seedling_rules, a_gap_of_one_cell_lets_the_farmer_through) {
    static const char *const ROWS[] = {".....", "#.#.#", "....."};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    seedling_state           state;
    seedling_start(&state, &TUNING, &ground, (rb_vec2){22.0f, 8.0f});
    walk(&state, 0.0f, 1.0f, 30);
    EXPECT_AT(state, 22.0f, 44.0f);
}

/* Coming down on the wall's top, from x 48 to 64, with only one side of the feet over it. */
RB_TEST(seedling_rules, a_side_of_the_feet_is_enough_to_be_stopped) {
    seedling_state state = walled((rb_vec2){46.0f, 5.0f});
    walk(&state, 0.0f, 1.0f, 60);
    EXPECT_AT(state, 46.0f, 13.0f);
    state = walled((rb_vec2){66.0f, 5.0f});
    walk(&state, 0.0f, 1.0f, 60);
    EXPECT_AT(state, 66.0f, 13.0f);
}

/* The wall's corner is at (48, 16): the step to the right brings the feet over it. */
RB_TEST(seedling_rules, a_corner_is_not_entered_on_a_diagonal) {
    seedling_state state = walled((rb_vec2){42.5f, 12.5f});
    walk(&state, 1.0f, 1.0f, 1);
    EXPECT_AT(state, 43.3485f, 13.0f);
}

/* Half a second in one step, 36 units: the wall, 16 thick, is in the second line they enter. */
RB_TEST(seedling_rules, a_long_step_does_not_jump_over_a_wall) {
    seedling_state    state = walled((rb_vec2){20.0f, 40.0f});
    seedling_controls controls = {.walk = {1.0f, 0.0f}};
    seedling_step(&state, &controls, 0.5f);
    EXPECT_AT(state, 43.0f, 40.0f);
    state = walled((rb_vec2){90.0f, 40.0f});
    controls.walk.x = -1.0f;
    seedling_step(&state, &controls, 0.5f);
    EXPECT_AT(state, 69.0f, 40.0f);
}

RB_TEST(seedling_rules, the_edges_of_the_garden_are_solid) {
    seedling_state state = walled((rb_vec2){20.0f, 10.0f});
    walk(&state, -1.0f, -1.0f, 60);
    EXPECT_AT(state, 5.0f, 3.0f);
    state = walled((rb_vec2){80.0f, 70.0f});
    walk(&state, 1.0f, 1.0f, 60);
    EXPECT_AT(state, 91.0f, 77.0f);
    RB_EXPECT(seedling_is_solid(&state.ground, -1, 0));
    RB_EXPECT(seedling_is_solid(&state.ground, 0, 5));
    RB_EXPECT(seedling_is_solid(&state.ground, 3, 2));
    RB_EXPECT(!seedling_is_solid(&state.ground, 5, 4));
}

/* A cell that became solid under the feet: they can leave it. */
RB_TEST(seedling_rules, who_stands_inside_something_solid_walks_out) {
    seedling_state state = walled((rb_vec2){56.0f, 40.0f});
    walk(&state, 1.0f, 0.0f, 30);
    EXPECT_AT(state, 91.0f, 40.0f);
    state = walled((rb_vec2){56.0f, 40.0f});
    walk(&state, -1.0f, 0.0f, 30);
    EXPECT_AT(state, 20.0f, 40.0f);
}

/* What the walk's animation runs on. */
RB_TEST(seedling_rules, the_walk_has_a_time_along_either_axis) {
    seedling_state state = walled((rb_vec2){20.0f, 40.0f});
    walk(&state, 1.0f, 0.0f, 1);
    RB_EXPECT_NEAR(state.farmer.walk_time, DT, 1e-6f);
    walk(&state, 0.0f, 1.0f, 1);
    RB_EXPECT_NEAR(state.farmer.walk_time, 2.0f * DT, 1e-6f);
}
