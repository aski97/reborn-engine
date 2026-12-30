/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's rules, on small gardens drawn as text: how the farmer walks, what it grows, who buys.
 */
#include "rb_test.h"

#include <string.h>

#include "seedling_rules.h"

#define DT (1.0f / 60.0f)

/*
 * The tests' own, so that tuning the game does not change what they expect. The
 * jobs take no time, but in the tests about them.
 */
static const seedling_tuning TUNING = {
    .walk_speed = 72.0f,
    .can_doses = 3,
    .watered_seconds = 30.0f,
    .thirsty_seconds = 60.0f,
    .dying_seconds = 30.0f,
    .wild_seconds = 20.0f,
    .wild_most = 2,
    .plants = {[SEEDLING_PLANT_CARROT] = {.grow_seconds = 40.0f, .start_seeds = 2},
               [SEEDLING_PLANT_TULIP] = {.grow_seconds = 90.0f, .start_seeds = 1},
               [SEEDLING_PLANT_PUMPKIN] = {.grow_seconds = 240.0f}},
};

#define EXPECT_AT(state, ex, ey) RB_EXPECT_VEC2_NEAR((state).farmer.position, ex, ey, 1e-3)

/*
 * `#` solid, `l` the land, `c` land in a lot still closed, `m` the meadow, `t` a tree of the wood
 * and `w` the well, both solid;
 * every row as long as the first.
 */
static seedling_ground garden(const char *const *rows, u32 count) {
    seedling_ground ground = {.width = (u32)strlen(rows[0]), .height = count};
    for (u32 y = 0; y < count; ++y) {
        for (u32 x = 0; x < ground.width; ++x) {
            char           at = rows[y][x];
            seedling_cell *cell = &ground.cells[y * ground.width + x];
            cell->solid = at == '#' || at == 'w' || at == 't';
            cell->closed = at == 'c';
            cell->place = at == 'l' || at == 'c' ? SEEDLING_PLACE_LAND
                          : at == 'm'            ? SEEDLING_PLACE_MEADOW
                          : at == 'w'            ? SEEDLING_PLACE_WELL
                          : at == 't'            ? SEEDLING_PLACE_WOOD
                                                 : SEEDLING_PLACE_NONE;
        }
    }
    return ground;
}

/* The farmer at `start` in a garden of 6x5 cells, 96x80 units, with a wall on column 3. */
static seedling_state walled(rb_vec2 start) {
    static const char *const ROWS[] = {"......", "...#..", "...#..", "...#..", "......"};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    seedling_state           state;
    seedling_start(&state, &TUNING, &ground, start, 1);
    return state;
}

static void walk(seedling_state *state, f32 x, f32 y, u32 steps) {
    seedling_controls controls = {.walk = {x, y}};
    seedling_events   events;
    for (u32 i = 0; i < steps; ++i) {
        seedling_step(state, NULL, 0, &controls, DT, &events);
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
    seedling_start(&state, &TUNING, &ground, (rb_vec2){22.0f, 8.0f}, 1);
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
    seedling_events   events;
    seedling_step(&state, NULL, 0, &controls, 0.5f, &events);
    EXPECT_AT(state, 43.0f, 40.0f);
    state = walled((rb_vec2){90.0f, 40.0f});
    controls.walk.x = -1.0f;
    seedling_step(&state, NULL, 0, &controls, 0.5f, &events);
    EXPECT_AT(state, 69.0f, 40.0f);
}

RB_TEST(seedling_rules, the_edges_of_the_garden_are_solid) {
    seedling_state state = walled((rb_vec2){20.0f, 10.0f});
    walk(&state, -1.0f, -1.0f, 60);
    EXPECT_AT(state, 5.0f, 3.0f);
    state = walled((rb_vec2){80.0f, 70.0f});
    walk(&state, 1.0f, 1.0f, 60);
    EXPECT_AT(state, 91.0f, 77.0f);
    RB_EXPECT(seedling_is_solid(&state.ground, (seedling_spot){-1, 0}));
    RB_EXPECT(seedling_is_solid(&state.ground, (seedling_spot){0, 5}));
    RB_EXPECT(seedling_is_solid(&state.ground, (seedling_spot){3, 2}));
    RB_EXPECT(!seedling_is_solid(&state.ground, (seedling_spot){5, 4}));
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

/* ============================================================================
 * Working the garden
 * ========================================================================== */

static const seedling_action HOE = {.type = SEEDLING_ACTION_HOE};
static const seedling_action WATER = {.type = SEEDLING_ACTION_WATER};
static const seedling_action FILL = {.type = SEEDLING_ACTION_FILL};
static const seedling_action GATHER = {.type = SEEDLING_ACTION_GATHER};
static const seedling_action CARROT = {.type = SEEDLING_ACTION_PLANT,
                                       .plant = SEEDLING_PLANT_CARROT};

/* The farmer in the middle of a garden: land below, the well above, meadow at its right. */
static seedling_state farm(void) {
    static const char *const ROWS[] = {".w.", "..m", "lll"};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    seedling_state           state;
    seedling_start(&state, &TUNING, &ground, (rb_vec2){24.0f, 24.0f}, 1);
    return state;
}

static seedling_cell *front(seedling_state *state) {
    seedling_spot spot = seedling_front_spot(&state->farmer);
    return &state->ground.cells[(u32)spot.y * state->ground.width + (u32)spot.x];
}

/* A step so short that no time passes: true when the action did what `type` says. */
static bool act(seedling_state *state, seedling_action action, seedling_event_type type) {
    seedling_events events;
    bool            can = seedling_can_act(state, action);
    seedling_step(state, &action, 1, &(seedling_controls){0}, 0.0f, &events);
    RB_EXPECT_EQ_UINT(events.count, can ? 1u : 0u);
    return events.count == 1 && events.items[0].type == type;
}

/* Whether nothing is done: an event says why when there is a reason to tell. */
static bool refused(seedling_state *state, seedling_action action) {
    seedling_events events;
    seedling_lack   lack = seedling_get_refusal(state, action);
    if (seedling_can_act(state, action)) {
        return false;
    }
    seedling_step(state, &action, 1, &(seedling_controls){0}, 0.0f, &events);
    if (lack == SEEDLING_LACK_NONE) {
        return events.count == 0;
    }
    return events.count == 1 && events.items[0].type == SEEDLING_EVENT_REFUSED &&
           events.items[0].lack == lack;
}

/* The seconds pass in steps of a tenth; how many events of `type` there were. */
static u32 wait(seedling_state *state, u32 seconds, seedling_event_type type) {
    seedling_events events;
    u32             count = 0;
    for (u32 i = 0; i < seconds * 10; ++i) {
        seedling_step(state, NULL, 0, &(seedling_controls){0}, 0.1f, &events);
        for (u32 j = 0; j < events.count; ++j) {
            count += events.items[j].type == type ? 1u : 0u;
        }
    }
    return count;
}

static seedling_condition condition(seedling_state *state) {
    return seedling_get_condition(&state->tuning, front(state));
}

/* A carrot in the cell in front, thirsty as every seed just planted. */
static seedling_state planted(void) {
    seedling_state state = farm();
    RB_EXPECT(act(&state, HOE, SEEDLING_EVENT_HOED));
    RB_EXPECT(act(&state, CARROT, SEEDLING_EVENT_PLANTED));
    return state;
}

/* What has run out: the cell is still the one for it, as a menu shows. */
RB_TEST(seedling_rules, a_cell_is_for_an_action_even_when_something_is_missing) {
    seedling_state state = farm();
    RB_EXPECT(!seedling_is_place_for(&state, CARROT));
    RB_EXPECT(act(&state, HOE, SEEDLING_EVENT_HOED));
    state.seeds[SEEDLING_PLANT_CARROT] = 0;
    RB_EXPECT(seedling_is_place_for(&state, CARROT) && !seedling_can_act(&state, CARROT));
    RB_EXPECT(seedling_get_lack(&state, CARROT) == SEEDLING_LACK_SEEDS);
    RB_EXPECT(refused(&state, CARROT));
    RB_EXPECT(!seedling_is_place_for(&state, HOE));
    front(&state)->plant = SEEDLING_PLANT_CARROT;
    state.water = 0;
    RB_EXPECT(seedling_is_place_for(&state, WATER) && !seedling_can_act(&state, WATER));
    RB_EXPECT(seedling_get_lack(&state, WATER) == SEEDLING_LACK_WATER);
    RB_EXPECT(refused(&state, WATER));
    RB_EXPECT(seedling_get_lack(&state, HOE) == SEEDLING_LACK_NONE); /* not a cell for it */
    front(&state)->plant = SEEDLING_PLANT_NONE;
    front(&state)->place = SEEDLING_PLACE_WELL;
    state.water = TUNING.can_doses;
    RB_EXPECT(!seedling_is_place_for(&state, WATER));
    RB_EXPECT(seedling_is_place_for(&state, FILL) && !seedling_can_act(&state, FILL));
    RB_EXPECT(seedling_get_lack(&state, FILL) == SEEDLING_LACK_NONE); /* a full can lacks nothing */
}

RB_TEST(seedling_rules, the_farmer_works_the_cell_it_faces) {
    const struct {
        seedling_facing facing;
        seedling_spot   spot;
    } cases[] = {{SEEDLING_FACING_DOWN, {1, 2}},
                 {SEEDLING_FACING_UP, {1, 0}},
                 {SEEDLING_FACING_LEFT, {0, 1}},
                 {SEEDLING_FACING_RIGHT, {2, 1}}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        seedling_spot spot = seedling_front_spot(
            &(seedling_farmer){.position = {24.0f, 24.0f}, .facing = cases[i].facing});
        RB_EXPECT_EQ_INT(spot.x, cases[i].spot.x);
        RB_EXPECT_EQ_INT(spot.y, cases[i].spot.y);
    }
    /* At the garden's edge there is no cell, and nothing to do. */
    seedling_state state = farm();
    state.farmer = (seedling_farmer){.position = {5.0f, 40.0f}, .facing = SEEDLING_FACING_LEFT};
    RB_EXPECT_EQ_INT(seedling_front_spot(&state.farmer).x, -1);
    RB_EXPECT(refused(&state, HOE));
    RB_EXPECT(refused(&state, WATER));
}

RB_TEST(seedling_rules, only_the_land_is_hoed_and_once) {
    seedling_state state = farm();
    RB_EXPECT(act(&state, HOE, SEEDLING_EVENT_HOED));
    RB_EXPECT(front(&state)->hoed);
    RB_EXPECT(refused(&state, HOE));
    static const seedling_facing ELSEWHERE[] = {SEEDLING_FACING_UP, SEEDLING_FACING_LEFT,
                                                SEEDLING_FACING_RIGHT};
    for (u32 i = 0; i < RB_ARRAY_COUNT(ELSEWHERE); ++i) {
        state.farmer.facing = ELSEWHERE[i];
        RB_EXPECT(refused(&state, HOE));
    }
}

RB_TEST(seedling_rules, a_seed_goes_in_hoed_soil_and_is_spent) {
    seedling_state state = farm();
    RB_EXPECT_EQ_UINT(state.seeds[SEEDLING_PLANT_CARROT], 2);
    RB_EXPECT(refused(&state, CARROT));
    RB_EXPECT(act(&state, HOE, SEEDLING_EVENT_HOED));
    seedling_action pumpkin = {.type = SEEDLING_ACTION_PLANT, .plant = SEEDLING_PLANT_PUMPKIN};
    RB_EXPECT(refused(&state, pumpkin)); /* none carried */
    RB_EXPECT(refused(&state, (seedling_action){.type = SEEDLING_ACTION_PLANT}));
    RB_EXPECT(act(&state, CARROT, SEEDLING_EVENT_PLANTED));
    RB_EXPECT_EQ_UINT(state.seeds[SEEDLING_PLANT_CARROT], 1);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_THIRSTY);
    RB_EXPECT(refused(&state, CARROT)); /* the cell is taken */
}

RB_TEST(seedling_rules, the_can_empties_and_is_filled_at_the_well) {
    seedling_state state = farm();
    RB_EXPECT(refused(&state, WATER)); /* soil with nothing in it */
    state = planted();
    for (u32 i = 0; i < 3; ++i) {
        RB_EXPECT(act(&state, WATER, SEEDLING_EVENT_WATERED));
    }
    RB_EXPECT_EQ_UINT(state.water, 0);
    RB_EXPECT(refused(&state, WATER));
    state.farmer.facing = SEEDLING_FACING_UP;
    RB_EXPECT(act(&state, FILL, SEEDLING_EVENT_FILLED));
    RB_EXPECT_EQ_UINT(state.water, 3);
    RB_EXPECT(refused(&state, FILL)); /* full */
}

/* Ripe after 40 s of water, two waterings; then it needs no more and waits. */
RB_TEST(seedling_rules, a_watered_plant_ripens_and_is_harvested) {
    seedling_state state = planted();
    RB_EXPECT(act(&state, WATER, SEEDLING_EVENT_WATERED));
    wait(&state, 20, SEEDLING_EVENT_RIPENED);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_GROWING);
    RB_EXPECT_NEAR(front(&state)->grown, 0.5f, 1e-3f);
    RB_EXPECT(refused(&state, GATHER));
    RB_EXPECT(act(&state, WATER, SEEDLING_EVENT_WATERED));
    RB_EXPECT_EQ_UINT(wait(&state, 21, SEEDLING_EVENT_RIPENED), 1);
    RB_EXPECT_EQ_UINT(wait(&state, 300, SEEDLING_EVENT_DIED), 0);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_RIPE);
    RB_EXPECT(refused(&state, WATER));
    RB_EXPECT(act(&state, GATHER, SEEDLING_EVENT_HARVESTED));
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_CARROT], 1);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_NONE);
    RB_EXPECT(act(&state, CARROT, SEEDLING_EVENT_PLANTED)); /* the soil is still hoed */
    RB_EXPECT_NEAR(front(&state)->grown, 0.0f, 0.0f);
}

/* 30 s of water, 60 of thirst, 30 dying: it stands still, and goes on once watered. */
RB_TEST(seedling_rules, a_plant_without_water_stops_then_dies) {
    seedling_state state = planted();
    RB_EXPECT(act(&state, WATER, SEEDLING_EVENT_WATERED));
    wait(&state, 31, SEEDLING_EVENT_DIED);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_THIRSTY);
    RB_EXPECT_NEAR(front(&state)->grown, 0.75f, 1e-3f);
    wait(&state, 60, SEEDLING_EVENT_DIED);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_DYING);
    RB_EXPECT_NEAR(front(&state)->grown, 0.75f, 1e-3f);
    RB_EXPECT(act(&state, WATER, SEEDLING_EVENT_WATERED));
    wait(&state, 4, SEEDLING_EVENT_DIED);
    RB_EXPECT_NEAR(front(&state)->grown, 0.85f, 1e-3f);
    front(&state)->grown = 0.0f; /* too far from ripe to end before the water */
    RB_EXPECT_EQ_UINT(wait(&state, 115, SEEDLING_EVENT_DIED), 0);
    RB_EXPECT_EQ_UINT(wait(&state, 2, SEEDLING_EVENT_DIED), 1);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_DEAD);
    RB_EXPECT(refused(&state, WATER));
    RB_EXPECT(refused(&state, CARROT));
    RB_EXPECT(act(&state, GATHER, SEEDLING_EVENT_REMOVED));
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_CARROT], 0);
    RB_EXPECT(front(&state)->hoed && !front(&state)->dead);
}

/* A step longer than the water lasts grows the plant by the water's part only. */
RB_TEST(seedling_rules, a_long_step_grows_no_more_than_the_water_allows) {
    seedling_state  state = planted();
    seedling_events events;
    RB_EXPECT(act(&state, WATER, SEEDLING_EVENT_WATERED));
    seedling_step(&state, NULL, 0, &(seedling_controls){0}, 80.0f, &events);
    RB_EXPECT_NEAR(front(&state)->grown, 0.75f, 1e-5f);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_THIRSTY);
}

/* The one meadow cell: seeds appear after 20 s, are gathered, and appear again. */
RB_TEST(seedling_rules, wild_seeds_appear_in_the_meadow_and_are_gathered) {
    seedling_state state = farm();
    state.farmer.facing = SEEDLING_FACING_RIGHT;
    RB_EXPECT_EQ_UINT(wait(&state, 19, SEEDLING_EVENT_APPEARED), 0);
    RB_EXPECT(refused(&state, GATHER));
    RB_EXPECT_EQ_UINT(wait(&state, 100, SEEDLING_EVENT_APPEARED), 1); /* no room for another */
    RB_EXPECT(act(&state, GATHER, SEEDLING_EVENT_FOUND));
    RB_EXPECT_EQ_UINT(state.seeds[SEEDLING_PLANT_CARROT], 3);
    RB_EXPECT_EQ_UINT(wait(&state, 21, SEEDLING_EVENT_APPEARED), 1);
}

/* A garden whose meadow is `row`, `#` a solid cell of it, after wild seeds had time to appear. */
static seedling_state meadow(const char *row, u64 seed) {
    seedling_ground ground = garden(&row, 1);
    for (u32 i = 0; i < ground.width; ++i) {
        ground.cells[i].place = SEEDLING_PLACE_MEADOW;
    }
    seedling_state state;
    seedling_start(&state, &TUNING, &ground, (rb_vec2){8.0f, 8.0f}, seed);
    return state;
}

RB_TEST(seedling_rules, wild_seeds_appear_on_free_cells_and_are_few) {
    seedling_state state = meadow("###m####", 1);
    RB_EXPECT_EQ_UINT(wait(&state, 100, SEEDLING_EVENT_APPEARED), 1);
    RB_EXPECT(state.ground.cells[3].wild);
    state = meadow("mmmmmmmm", 1);
    RB_EXPECT_EQ_UINT(wait(&state, 100, SEEDLING_EVENT_APPEARED), 2);
}

/* The same seed the same places, others elsewhere; the event says where. */
RB_TEST(seedling_rules, where_wild_seeds_appear_follows_the_seed) {
    i32 first = -1;
    u32 elsewhere = 0;
    for (u64 seed = 1; seed <= 8; ++seed) {
        seedling_state  a = meadow("mmmmmmmmmmmmmmmm", seed);
        seedling_state  b = a;
        seedling_events in_a;
        seedling_events in_b;
        seedling_step(&a, NULL, 0, &(seedling_controls){0}, 20.0f, &in_a);
        seedling_step(&b, NULL, 0, &(seedling_controls){0}, 20.0f, &in_b);
        RB_REQUIRE(in_a.count == 1 && in_b.count == 1);
        i32 x = in_a.items[0].spot.x;
        RB_EXPECT_EQ_INT(x, in_b.items[0].spot.x);
        RB_EXPECT(a.ground.cells[x].wild);
        first = seed == 1 ? x : first;
        elsewhere += x != first ? 1u : 0u;
    }
    RB_EXPECT(elsewhere > 0);
}

/* 9 s of water: a tenth of a tulip's 90, more of a carrot's 40. */
RB_TEST(seedling_rules, each_plant_grows_in_its_own_time) {
    seedling_state state = farm();
    seedling_cell *cells = state.ground.cells;
    cells[6] = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_CARROT};
    cells[7] = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP};
    wait(&state, 9, SEEDLING_EVENT_RIPENED);
    RB_EXPECT_NEAR(cells[6].grown, 0.225f, 1e-3f);
    RB_EXPECT_NEAR(cells[7].grown, 0.1f, 1e-3f);
}

RB_TEST(seedling_rules, the_actions_of_a_step_are_done_in_order) {
    seedling_state        state = farm();
    const seedling_action actions[] = {HOE, CARROT, WATER};
    seedling_events       events;
    seedling_step(&state, actions, RB_ARRAY_COUNT(actions), &(seedling_controls){0}, 0.0f, &events);
    RB_REQUIRE(events.count == 3);
    RB_EXPECT(events.items[0].type == SEEDLING_EVENT_HOED);
    RB_EXPECT(events.items[1].type == SEEDLING_EVENT_PLANTED);
    RB_EXPECT(events.items[2].type == SEEDLING_EVENT_WATERED);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_GROWING);
}

/* Told only of ground, or trees, that would be worked if they were the farmer's. */
RB_TEST(seedling_rules, what_is_not_the_farmers_is_refused_with_the_reason) {
    const struct {
        const char     *front;
        seedling_action action;
        seedling_lack   lack;
    } cases[] = {{"m", HOE, SEEDLING_LACK_LAND},  {".", HOE, SEEDLING_LACK_LAND},
                 {"t", HOE, SEEDLING_LACK_LAND},  {"c", HOE, SEEDLING_LACK_LOT},
                 {"#", HOE, SEEDLING_LACK_NONE},  {"w", HOE, SEEDLING_LACK_NONE},
                 {"l", HOE, SEEDLING_LACK_NONE},  {"w", FILL, SEEDLING_LACK_ROOM},
                 {"m", FILL, SEEDLING_LACK_NONE}, {"l", CARROT, SEEDLING_LACK_NONE}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        const char *const rows[] = {".", cases[i].front};
        seedling_ground   ground = garden(rows, RB_ARRAY_COUNT(rows));
        seedling_state    state;
        seedling_start(&state, &TUNING, &ground, (rb_vec2){8.0f, 8.0f}, 1);
        RB_EXPECT(seedling_get_refusal(&state, cases[i].action) == cases[i].lack);
        RB_EXPECT(cases[i].lack == SEEDLING_LACK_NONE || refused(&state, cases[i].action));
        /* Past the garden's edge there is nothing to tell. */
        state.farmer.facing = SEEDLING_FACING_UP;
        RB_EXPECT(seedling_get_refusal(&state, cases[i].action) == SEEDLING_LACK_NONE);
    }
}

/* A tree on the land: its cell is not soil. */
RB_TEST(seedling_rules, what_is_solid_is_not_hoed) {
    seedling_state state = farm();
    front(&state)->solid = true;
    RB_EXPECT(refused(&state, HOE));
}

/* A lot for sale at the farmer's right: seen, never entered nor worked, until it is opened. */
RB_TEST(seedling_rules, a_closed_lot_is_neither_entered_nor_worked) {
    static const char *const ROWS[] = {"llcc", "llcc"};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    seedling_state           state;
    seedling_start(&state, &TUNING, &ground, (rb_vec2){24.0f, 8.0f}, 1);
    walk(&state, 1.0f, 0.0f, 30);
    EXPECT_AT(state, 27.0f, 8.0f);
    RB_EXPECT(!seedling_is_place_for(&state, HOE));
    RB_EXPECT(refused(&state, HOE));
    /* A pond in there is no nearer. */
    front(&state)->place = SEEDLING_PLACE_WELL;
    state.water = 0;
    RB_EXPECT(refused(&state, FILL));
    front(&state)->place = SEEDLING_PLACE_LAND;
    front(&state)->closed = false;
    RB_EXPECT(act(&state, HOE, SEEDLING_EVENT_HOED));
    walk(&state, 1.0f, 0.0f, 30);
    EXPECT_AT(state, 43.0f, 8.0f); /* in it, as far as the next cell still closed */
}

/* ============================================================================
 * Obstacles
 * ========================================================================== */

/* The farm, its land in front covered. */
static seedling_state covered(seedling_obstacle obstacle) {
    seedling_state state = farm();
    front(&state)->obstacle = obstacle;
    return state;
}

/* A level less than it takes and it stays; then it is gone, and its cell is soil again. */
RB_TEST(seedling_rules, each_obstacle_is_cleared_with_its_tool) {
    const struct {
        seedling_obstacle    obstacle;
        seedling_action_type action;
        seedling_tool        tool;
        u32                  level;
    } cases[] = {
        {SEEDLING_OBSTACLE_WEEDS, SEEDLING_ACTION_PULL, SEEDLING_TOOL_HANDS, 0},
        {SEEDLING_OBSTACLE_TREE, SEEDLING_ACTION_CHOP, SEEDLING_TOOL_AXE, 1},
        {SEEDLING_OBSTACLE_STONE, SEEDLING_ACTION_BREAK, SEEDLING_TOOL_PICKAXE, 1},
        {SEEDLING_OBSTACLE_TRUNK, SEEDLING_ACTION_CHOP, SEEDLING_TOOL_AXE, 2},
        {SEEDLING_OBSTACLE_BOULDER, SEEDLING_ACTION_BREAK, SEEDLING_TOOL_PICKAXE, 2},
        {SEEDLING_OBSTACLE_BRAMBLES, SEEDLING_ACTION_MOW, SEEDLING_TOOL_SCYTHE, 1},
    };
    RB_EXPECT_EQ_UINT(RB_ARRAY_COUNT(cases), SEEDLING_OBSTACLE_COUNT - 1);
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        seedling_state  state = covered(cases[i].obstacle);
        seedling_action clear = {.type = cases[i].action};
        if (cases[i].level > 0) {
            state.tools[cases[i].tool] = cases[i].level - 1;
            RB_EXPECT(seedling_is_place_for(&state, clear));
            RB_EXPECT(seedling_get_lack(&state, clear) == SEEDLING_LACK_TOOL);
            RB_EXPECT(refused(&state, clear));
            RB_EXPECT(front(&state)->obstacle == cases[i].obstacle);
            state.tools[cases[i].tool] = cases[i].level;
        }
        RB_EXPECT(cases[i].level <= seedling_tool_top_level(cases[i].tool));
        RB_EXPECT(act(&state, clear, SEEDLING_EVENT_CLEARED));
        RB_EXPECT(!seedling_is_place_for(&state, clear));
        RB_EXPECT(act(&state, HOE, SEEDLING_EVENT_HOED));
    }
}

/* What the farmer can be given: past it, no tool has a picture nor a use. */
RB_TEST(seedling_rules, only_the_axe_and_the_pickaxe_have_a_better_one) {
    RB_EXPECT_EQ_UINT(seedling_tool_top_level(SEEDLING_TOOL_HANDS), 0);
    RB_EXPECT_EQ_UINT(seedling_tool_top_level(SEEDLING_TOOL_AXE), 2);
    RB_EXPECT_EQ_UINT(seedling_tool_top_level(SEEDLING_TOOL_PICKAXE), 2);
    RB_EXPECT_EQ_UINT(seedling_tool_top_level(SEEDLING_TOOL_SCYTHE), 1);
}

RB_TEST(seedling_rules, an_event_says_what_was_cleared_or_refused) {
    seedling_state        state = covered(SEEDLING_OBSTACLE_TRUNK);
    const seedling_action chop = {.type = SEEDLING_ACTION_CHOP};
    seedling_events       events;
    for (u32 level = 1; level <= 2; ++level) {
        state.tools[SEEDLING_TOOL_AXE] = level;
        seedling_step(&state, &chop, 1, &(seedling_controls){0}, 0.0f, &events);
        RB_REQUIRE_EQ_UINT(events.count, 1);
        RB_EXPECT(events.items[0].type ==
                  (level == 1 ? SEEDLING_EVENT_REFUSED : SEEDLING_EVENT_CLEARED));
        RB_EXPECT(events.items[0].obstacle == SEEDLING_OBSTACLE_TRUNK);
        RB_EXPECT_EQ_INT(events.items[0].spot.x, 1);
        RB_EXPECT_EQ_INT(events.items[0].spot.y, 2);
    }
}

/* Nothing else, by a farmer with every tool: neither the hoe nor another obstacle's way. */
RB_TEST(seedling_rules, a_covered_cell_takes_only_what_clears_it) {
    for (u32 kind = SEEDLING_OBSTACLE_NONE + 1; kind < SEEDLING_OBSTACLE_COUNT; ++kind) {
        seedling_state state = covered((seedling_obstacle)kind);
        for (u32 tool = SEEDLING_TOOL_HANDS + 1; tool < SEEDLING_TOOL_COUNT; ++tool) {
            state.tools[tool] = seedling_tool_top_level((seedling_tool)tool);
        }
        for (u32 type = 0; type < SEEDLING_ACTION_COUNT; ++type) {
            seedling_action action = {.type = (seedling_action_type)type,
                                      .plant = SEEDLING_PLANT_CARROT};
            RB_EXPECT(seedling_can_act(&state, action) ==
                      (action.type == seedling_obstacle_clearing((seedling_obstacle)kind).action));
        }
    }
}

/* Down from the middle of the cell above, whose edge is at 32. */
RB_TEST(seedling_rules, only_weeds_are_walked_through) {
    for (u32 kind = SEEDLING_OBSTACLE_NONE; kind < SEEDLING_OBSTACLE_COUNT; ++kind) {
        seedling_state state = covered((seedling_obstacle)kind);
        bool           open = kind == SEEDLING_OBSTACLE_NONE || kind == SEEDLING_OBSTACLE_WEEDS;
        walk(&state, 0.0f, 1.0f, 60);
        EXPECT_AT(state, 24.0f, open ? 45.0f : 29.0f);
    }
}

/* An obstacle may stand in the meadow too: no seeds under it. */
RB_TEST(seedling_rules, wild_seeds_do_not_appear_under_an_obstacle) {
    seedling_state state = meadow("mm", 1);
    state.ground.cells[0].obstacle = SEEDLING_OBSTACLE_WEEDS;
    RB_EXPECT_EQ_UINT(wait(&state, 100, SEEDLING_EVENT_APPEARED), 1);
    RB_EXPECT(state.ground.cells[1].wild);
}

/* ============================================================================
 * Other numbers
 * ========================================================================== */

/* Twice as slow from now on: half way stays half way, ripe stays ripe, dead stays dead. */
RB_TEST(seedling_rules, other_numbers_leave_the_garden_as_it_is) {
    seedling_state state = planted();
    RB_EXPECT(act(&state, WATER, SEEDLING_EVENT_WATERED));
    wait(&state, 20, SEEDLING_EVENT_RIPENED);
    seedling_cell *cells = state.ground.cells;
    cells[6] = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_CARROT, .grown = 1.0f};
    cells[8] = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_CARROT, .dead = true};
    seedling_tuning slower = TUNING;
    slower.plants[SEEDLING_PLANT_CARROT].grow_seconds = 80.0f;
    slower.dying_seconds = 600.0f;
    slower.can_doses = 1;
    seedling_retune(&state, &slower);
    RB_EXPECT_NEAR(front(&state)->grown, 0.5f, 1e-3f);
    RB_EXPECT(seedling_get_condition(&state.tuning, &cells[6]) == SEEDLING_CONDITION_RIPE);
    RB_EXPECT(seedling_get_condition(&state.tuning, &cells[8]) == SEEDLING_CONDITION_DEAD);
    RB_EXPECT_EQ_UINT(state.water, 1);
    wait(&state, 8, SEEDLING_EVENT_RIPENED);
    RB_EXPECT_NEAR(front(&state)->grown, 0.6f, 1e-3f);
}

/* A watering that lasts longer from now on waters no plant: who was thirsty still is. */
RB_TEST(seedling_rules, other_numbers_water_no_plant) {
    seedling_state state = planted();
    seedling_cell *cells = state.ground.cells;
    cells[6] = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP, .dry = 100.0f};
    cells[8] = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP, .dry = 10.0f};
    seedling_tuning longer = TUNING;
    longer.watered_seconds = 300.0f;
    seedling_retune(&state, &longer);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_THIRSTY);
    RB_EXPECT(seedling_get_condition(&state.tuning, &cells[6]) == SEEDLING_CONDITION_THIRSTY);
    /* The one still watered has more of it. */
    RB_EXPECT(seedling_get_condition(&state.tuning, &cells[8]) == SEEDLING_CONDITION_GROWING);
    RB_EXPECT_NEAR(cells[8].dry, 10.0f, 0.0f);
}

/* ============================================================================
 * Jobs
 * ========================================================================== */

/* The farm, where hoeing takes half a second and the rest a quarter. */
static seedling_state working(void) {
    seedling_state state = farm();
    for (u32 i = 0; i < SEEDLING_ACTION_COUNT; ++i) {
        state.tuning.job_seconds[i] = 0.25f;
    }
    state.tuning.job_seconds[SEEDLING_ACTION_HOE] = 0.5f;
    return state;
}

/* A step of an eighth of a second, exact in binary: how many events. `action` may be NULL. */
static u32 work(seedling_state *state, const seedling_action *action, f32 x, f32 y) {
    seedling_controls controls = {.walk = {x, y}};
    seedling_events   events;
    seedling_step(state, action, action != NULL ? 1u : 0u, &controls, 0.125f, &events);
    return events.count;
}

RB_TEST(seedling_rules, a_job_does_its_effect_at_the_end) {
    seedling_state state = working();
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.0f, 0.0f);
    RB_EXPECT_EQ_UINT(work(&state, &HOE, 0.0f, 0.0f), 0);
    RB_EXPECT(state.job.active && !front(&state)->hoed);
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.25f, 0.0f);
    work(&state, NULL, 0.0f, 0.0f);
    RB_EXPECT_EQ_UINT(work(&state, NULL, 0.0f, 0.0f), 0);
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.75f, 0.0f);
    RB_EXPECT_EQ_UINT(work(&state, NULL, 0.0f, 0.0f), 1);
    RB_EXPECT(!state.job.active && front(&state)->hoed);
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.0f, 0.0f);
}

/* Held since before, it does not interrupt; the farmer neither walks nor turns until the end. */
RB_TEST(seedling_rules, a_direction_already_held_waits_for_the_end_of_the_job) {
    seedling_state state = working();
    work(&state, &HOE, 1.0f, 0.0f);
    for (u32 i = 0; i < 2; ++i) {
        work(&state, NULL, 1.0f, 0.0f);
    }
    RB_EXPECT(state.job.active && state.farmer.facing == SEEDLING_FACING_DOWN);
    EXPECT_AT(state, 24.0f, 24.0f);
    RB_EXPECT_EQ_UINT(work(&state, NULL, 1.0f, 0.0f), 1);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_RIGHT);
    EXPECT_AT(state, 33.0f, 24.0f);
}

/* The same step, a direction just pressed. */
static u32 press(seedling_state *state, const seedling_action *action, f32 x, f32 y) {
    seedling_controls controls = {.walk = {x, y}, .pressed = true};
    seedling_events   events;
    seedling_step(state, action, action != NULL ? 1u : 0u, &controls, 0.125f, &events);
    return events.count;
}

/* The press counts, not where the keys held lead: two opposite ones lead nowhere. */
RB_TEST(seedling_rules, a_direction_pressed_interrupts_the_job_which_costs_nothing) {
    const struct {
        rb_vec2 held; /* as the job begins */
        rb_vec2 then;
        bool    pressed;
    } cases[] = {
        {{0.0f, 0.0f}, {1.0f, 0.0f}, true},   /* the first one */
        {{1.0f, 0.0f}, {0.0f, 0.0f}, true},   /* left, with right held */
        {{1.0f, 0.0f}, {1.0f, 0.0f}, true},   /* let go and pressed again */
        {{1.0f, 0.0f}, {0.0f, 0.0f}, false},  /* let go */
        {{0.0f, 0.0f}, {-1.0f, 0.0f}, false}, /* right let go, with left held */
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        seedling_state state = working();
        front(&state)->hoed = true;
        work(&state, &CARROT, cases[i].held.x, cases[i].held.y);
        u32 events = (cases[i].pressed ? press : work)(&state, NULL, cases[i].then.x, 0.0f);
        RB_EXPECT_EQ_UINT(events, cases[i].pressed ? 0u : 1u);
        RB_EXPECT(!state.job.active && state.job.done == !cases[i].pressed);
        RB_EXPECT_EQ_UINT(state.seeds[SEEDLING_PLANT_CARROT], cases[i].pressed ? 2u : 1u);
        /* It walks at once, in the step that interrupts. */
        RB_EXPECT((state.farmer.walk_time > 0.0f) == (cases[i].then.x != 0.0f));
    }
}

/* Both keys in one step, whichever came first: the job is not lost. */
RB_TEST(seedling_rules, a_direction_pressed_as_the_job_begins_does_not_interrupt) {
    seedling_state state = working();
    press(&state, &HOE, 1.0f, 0.0f);
    RB_EXPECT(state.job.active);
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.25f, 0.0f);
}

RB_TEST(seedling_rules, a_job_interrupted_begins_again_from_nothing) {
    seedling_state state = working();
    work(&state, &HOE, 0.0f, 0.0f);
    work(&state, NULL, 0.0f, 0.0f);
    press(&state, NULL, 0.0f, 0.0f);
    RB_EXPECT(!state.job.active);
    work(&state, &HOE, 0.0f, 0.0f);
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.25f, 0.0f);
}

RB_TEST(seedling_rules, an_action_during_a_job_does_nothing) {
    seedling_state state = working();
    state.water = 0;
    work(&state, &HOE, 0.0f, 0.0f);
    work(&state, &HOE, 0.0f, 0.0f);
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.5f, 0.0f);
    work(&state, &CARROT, 0.0f, 0.0f);
    RB_EXPECT(state.job.action.type == SEEDLING_ACTION_HOE);
    RB_EXPECT_EQ_UINT(work(&state, &CARROT, 0.0f, 0.0f), 1);
    RB_EXPECT(front(&state)->plant == SEEDLING_PLANT_NONE && !state.job.active);
}

/* The garden goes on under the watering: the plant dies a moment before its end. */
RB_TEST(seedling_rules, a_job_ends_when_the_cell_no_longer_takes_it) {
    seedling_state state = working();
    *front(&state) = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_CARROT, .dry = 119.95f};
    RB_EXPECT_EQ_UINT(work(&state, &WATER, 0.0f, 0.0f), 1);
    RB_EXPECT(front(&state)->dead);
    RB_EXPECT_EQ_UINT(work(&state, NULL, 0.0f, 0.0f), 0);
    RB_EXPECT(!state.job.active);
    RB_EXPECT_EQ_UINT(state.water, 3);
}

/* The same axe, two times: the trunk's is not the tree's, nor the action's. */
RB_TEST(seedling_rules, an_obstacle_takes_its_own_time) {
    const seedling_action chop = {.type = SEEDLING_ACTION_CHOP};
    seedling_state        state = working();
    state.tools[SEEDLING_TOOL_AXE] = 2;
    state.tuning.clear_seconds[SEEDLING_OBSTACLE_TREE] = 0.5f;
    state.tuning.clear_seconds[SEEDLING_OBSTACLE_TRUNK] = 1.0f;
    front(&state)->obstacle = SEEDLING_OBSTACLE_TREE;
    work(&state, &chop, 0.0f, 0.0f);
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.25f, 0.0f);
    press(&state, NULL, 0.0f, 0.0f);
    RB_EXPECT(front(&state)->obstacle == SEEDLING_OBSTACLE_TREE); /* left: it still stands */
    front(&state)->obstacle = SEEDLING_OBSTACLE_TRUNK;
    work(&state, &chop, 0.0f, 0.0f);
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.125f, 0.0f);
    for (u32 i = 0; i < 6; ++i) {
        RB_EXPECT_EQ_UINT(work(&state, NULL, 0.0f, 0.0f), 0);
    }
    RB_EXPECT_EQ_UINT(work(&state, NULL, 0.0f, 0.0f), 1);
    RB_EXPECT(front(&state)->obstacle == SEEDLING_OBSTACLE_NONE && !state.job.active);
}

/* Shorter from now on than what is already done: it ends at the next step. */
RB_TEST(seedling_rules, a_job_under_way_takes_the_new_numbers) {
    seedling_state  state = working();
    seedling_tuning faster = state.tuning;
    faster.job_seconds[SEEDLING_ACTION_HOE] = 0.0f;
    work(&state, &HOE, 0.0f, 0.0f);
    seedling_retune(&state, &faster);
    RB_EXPECT_NEAR(seedling_job_progress(&state), 0.0f, 0.0f);
    RB_EXPECT_EQ_UINT(work(&state, NULL, 0.0f, 0.0f), 1);
    RB_EXPECT(front(&state)->hoed);
}

/* ============================================================================
 * The stall and its customers
 * ========================================================================== */

static const seedling_action STOCK = {.type = SEEDLING_ACTION_STOCK};
static const seedling_action OPEN = {.type = SEEDLING_ACTION_OPEN};
static const seedling_action CLOSE = {.type = SEEDLING_ACTION_CLOSE};

/*
 * The farmer below the stall, open, on a road from 0 to 96 with the stop at 40. A customer
 * comes every 10 s, or 30 when it is closed, walks a cell a second and looks for 1 s: 2.5 s to the
 * stall, gone 7 s after it came. Steps of a quarter of a second, exact.
 */
#define MARKET_DT 0.25f

static seedling_state market(u64 seed) {
    static const char *const ROWS[] = {"......", "......"};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    ground.cells[2] = (seedling_cell){.place = SEEDLING_PLACE_STALL, .solid = true};
    ground.road = (seedling_road){.y = 24.0f, .from_x = 0.0f, .stall_x = 40.0f, .to_x = 96.0f};
    seedling_tuning tuning = TUNING;
    tuning.shelf_room = 5;
    tuning.customer_seconds = 10.0f;
    tuning.customer_closed_seconds = 30.0f;
    tuning.customer_speed = 16.0f;
    tuning.customer_look_seconds = 1.0f;
    tuning.plants[SEEDLING_PLANT_CARROT].price = 12;
    tuning.plants[SEEDLING_PLANT_CARROT].wanted = 1;
    tuning.plants[SEEDLING_PLANT_TULIP].price = 55;
    tuning.plants[SEEDLING_PLANT_PUMPKIN].price = 300;
    seedling_state state;
    seedling_start(&state, &tuning, &ground, (rb_vec2){40.0f, 24.0f}, seed);
    state.farmer.facing = SEEDLING_FACING_UP;
    state.stall_open = true;
    state.customer_time = 0.0f;
    return state;
}

/* So many seconds, `action`, or NULL, in the first step. Returns the last event there was. */
static seedling_event pass(seedling_state *state, const seedling_action *action, f32 seconds) {
    const seedling_controls still = {0};
    static seedling_events  events; /* too large for the stack */
    seedling_event          last = {.type = SEEDLING_EVENT_APPEARED};
    for (f32 at = 0.0f; at < seconds; at += MARKET_DT) {
        seedling_step(state, action, action != NULL ? 1u : 0u, &still, MARKET_DT, &events);
        last = events.count > 0 ? events.items[events.count - 1] : last;
        action = NULL;
    }
    return last;
}

RB_TEST(seedling_rules, the_harvest_goes_on_the_shelves_a_piece_of_each_in_turn) {
    seedling_state state = market(1);
    RB_EXPECT(seedling_get_lack(&state, STOCK) == SEEDLING_LACK_HARVEST);
    state.harvest[SEEDLING_PLANT_CARROT] = 9;
    state.harvest[SEEDLING_PLANT_PUMPKIN] = 2;
    RB_EXPECT(seedling_can_act(&state, STOCK));
    RB_EXPECT(pass(&state, &STOCK, MARKET_DT).type == SEEDLING_EVENT_STOCKED);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 3);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_PUMPKIN], 2);
    RB_EXPECT_EQ_UINT(seedling_count_shelved(&state), 5);
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_CARROT], 6);
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_PUMPKIN], 0);
}

RB_TEST(seedling_rules, full_shelves_take_no_more) {
    seedling_state state = market(1);
    state.harvest[SEEDLING_PLANT_TULIP] = 1;
    state.shelves[SEEDLING_PLANT_CARROT] = 5;
    RB_EXPECT(seedling_get_refusal(&state, STOCK) == SEEDLING_LACK_SHELVES);
    RB_EXPECT(!seedling_can_act(&state, STOCK));
    seedling_event refused = pass(&state, &STOCK, MARKET_DT);
    RB_EXPECT(refused.type == SEEDLING_EVENT_REFUSED && refused.lack == SEEDLING_LACK_SHELVES);
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_TULIP], 1);
    /* Fewer from now on: what is there stays, and is sold. */
    seedling_tuning smaller = state.tuning;
    smaller.shelf_room = 2;
    seedling_retune(&state, &smaller);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 5);
    RB_EXPECT(!seedling_can_act(&state, STOCK));
}

RB_TEST(seedling_rules, only_the_stall_has_shelves) {
    seedling_state state = market(1);
    state.harvest[SEEDLING_PLANT_CARROT] = 1;
    state.farmer.facing = SEEDLING_FACING_LEFT;
    RB_EXPECT(!seedling_is_place_for(&state, STOCK));
    pass(&state, &STOCK, MARKET_DT);
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_CARROT], 1);
}

RB_TEST(seedling_rules, a_customer_comes_buys_a_piece_and_goes) {
    seedling_state state = market(1);
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    pass(&state, NULL, 9.75f);
    RB_EXPECT_EQ_UINT(state.customer_count, 0);
    pass(&state, NULL, MARKET_DT);
    RB_REQUIRE(state.customer_count == 1);
    const seedling_customer *customer = &state.customers[0];
    RB_EXPECT(customer->wants == SEEDLING_PLANT_CARROT);
    RB_EXPECT(customer->phase == SEEDLING_CUSTOMER_PHASE_COMING);
    RB_EXPECT_EQ_UINT(customer->id, 0);
    pass(&state, NULL, 2.25f);
    RB_EXPECT(customer->phase == SEEDLING_CUSTOMER_PHASE_LOOKING);
    RB_EXPECT_NEAR(customer->x, 40.0f, 0.0f);
    RB_EXPECT_EQ_UINT(state.money, 0);
    seedling_event sold = pass(&state, NULL, 1.0f);
    RB_EXPECT(sold.type == SEEDLING_EVENT_SOLD && sold.plant == SEEDLING_PLANT_CARROT);
    RB_EXPECT(sold.spot.x == 2 && sold.spot.y == 1);
    RB_EXPECT(customer->phase == SEEDLING_CUSTOMER_PHASE_LEAVING);
    RB_EXPECT(customer->outcome == SEEDLING_OUTCOME_SERVED && state.stall_open);
    RB_EXPECT_EQ_UINT(state.money, 12);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 1);
    /* 56 units to the end of the road. */
    pass(&state, NULL, 3.25f);
    RB_EXPECT_EQ_UINT(state.customer_count, 1);
    RB_EXPECT_EQ_UINT(state.customers[0].id, 0);
    pass(&state, NULL, MARKET_DT);
    RB_EXPECT_EQ_UINT(state.customer_count, 0);
}

/* A step takes it past the stop, 4 units long: it stands there all the same. */
RB_TEST(seedling_rules, a_customer_stops_at_the_stall_and_not_past_it) {
    seedling_state state = market(1);
    state.ground.road.stall_x = 41.0f;
    pass(&state, NULL, 12.75f);
    RB_REQUIRE(state.customer_count == 1);
    RB_EXPECT(state.customers[0].phase == SEEDLING_CUSTOMER_PHASE_LOOKING);
    RB_EXPECT_NEAR(state.customers[0].x, 41.0f, 0.0f);
}

/* A pumpkin is no carrot: the customer goes, and nothing is lost by it. */
RB_TEST(seedling_rules, a_customer_takes_nothing_else_than_what_it_wants) {
    seedling_state state = market(1);
    state.shelves[SEEDLING_PLANT_PUMPKIN] = 1;
    seedling_event missed = pass(&state, NULL, 13.25f);
    RB_EXPECT(missed.type == SEEDLING_EVENT_MISSED && missed.plant == SEEDLING_PLANT_CARROT);
    RB_EXPECT(state.customers[0].outcome == SEEDLING_OUTCOME_MISSED && state.stall_open);
    RB_EXPECT_EQ_UINT(state.money, 0);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_PUMPKIN], 1);
}

/* Closed as it starts: it opens for something to sell, and keeps it when it closes. */
RB_TEST(seedling_rules, the_stall_is_opened_and_closed_by_the_farmer) {
    seedling_state state = market(1);
    seedling_start(&state, &state.tuning, &state.ground, state.farmer.position, 1);
    state.farmer.facing = SEEDLING_FACING_UP;
    RB_EXPECT(!state.stall_open && !seedling_is_place_for(&state, CLOSE));
    seedling_event refused = pass(&state, &OPEN, MARKET_DT);
    RB_EXPECT(refused.type == SEEDLING_EVENT_REFUSED && refused.lack == SEEDLING_LACK_HARVEST);
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    RB_EXPECT(pass(&state, &OPEN, MARKET_DT).type == SEEDLING_EVENT_OPENED);
    RB_EXPECT(state.stall_open && !seedling_is_place_for(&state, OPEN));
    RB_EXPECT(pass(&state, &CLOSE, MARKET_DT).type == SEEDLING_EVENT_CLOSED);
    RB_EXPECT(!state.stall_open);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 2);
}

RB_TEST(seedling_rules, the_stall_closes_with_the_last_piece_sold) {
    seedling_state state = market(1);
    state.shelves[SEEDLING_PLANT_CARROT] = 1;
    RB_EXPECT(pass(&state, NULL, 13.25f).type == SEEDLING_EVENT_CLOSED);
    RB_EXPECT(!state.stall_open);
    RB_EXPECT_EQ_UINT(state.money, 12);
    RB_EXPECT(state.customers[0].outcome == SEEDLING_OUTCOME_SERVED);
}

/* Fewer come, the first of a new garden in half the time; whoever does goes without buying. */
RB_TEST(seedling_rules, few_pass_by_a_closed_stall_and_go) {
    seedling_state state = market(1);
    seedling_start(&state, &state.tuning, &state.ground, state.farmer.position, 1);
    state.shelves[SEEDLING_PLANT_CARROT] = 1;
    pass(&state, NULL, 14.75f);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 0);
    RB_EXPECT(pass(&state, NULL, 3.5f).type == SEEDLING_EVENT_PASSED);
    RB_EXPECT(state.customers[0].outcome == SEEDLING_OUTCOME_CLOSED);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 1);
    RB_EXPECT_EQ_UINT(state.money, 0);
    pass(&state, NULL, 26.5f);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 1);
    pass(&state, NULL, MARKET_DT);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 2);
}

/* It counts once they have looked: opened or closed while they were on their way. */
RB_TEST(seedling_rules, a_customer_on_the_way_finds_the_stall_as_it_is_by_then) {
    seedling_state state = market(1);
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    pass(&state, NULL, 11.0f);
    pass(&state, &CLOSE, MARKET_DT);
    RB_EXPECT(pass(&state, NULL, 2.0f).type == SEEDLING_EVENT_PASSED);
    state = market(1);
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    state.stall_open = false;
    state.customer_time = 20.0f;
    pass(&state, NULL, 11.0f);
    RB_EXPECT_EQ_UINT(state.customer_count, 1);
    pass(&state, &OPEN, MARKET_DT);
    RB_EXPECT(pass(&state, NULL, 2.0f).type == SEEDLING_EVENT_SOLD);
}

/* The pumpkin, wanted most, is not: the farmer never had its seeds. Three carrots a tulip. */
RB_TEST(seedling_rules, customers_ask_for_the_plants_unlocked_by_how_much_each_is_wanted) {
    seedling_state state = market(7);
    RB_EXPECT(state.unlocked[SEEDLING_PLANT_CARROT] && state.unlocked[SEEDLING_PLANT_TULIP]);
    RB_EXPECT(!state.unlocked[SEEDLING_PLANT_PUMPKIN]);
    state.tuning.plants[SEEDLING_PLANT_CARROT].wanted = 3;
    state.tuning.plants[SEEDLING_PLANT_TULIP].wanted = 1;
    state.tuning.plants[SEEDLING_PLANT_PUMPKIN].wanted = 100;
    u32 asked[SEEDLING_PLANT_COUNT] = {0};
    for (u32 i = 0; i < 400; ++i) {
        ++asked[pass(&state, NULL, 10.0f).plant];
    }
    /* The first ten seconds have nobody at the stall. */
    RB_EXPECT_EQ_UINT(asked[SEEDLING_PLANT_CARROT] + asked[SEEDLING_PLANT_TULIP], 399);
    RB_EXPECT(asked[SEEDLING_PLANT_TULIP] > 70 && asked[SEEDLING_PLANT_TULIP] < 130);
    RB_EXPECT_EQ_UINT(asked[SEEDLING_PLANT_PUMPKIN], 0);
}

/* None at all, not even one who goes in the step it came. */
RB_TEST(seedling_rules, nobody_comes_without_a_road_or_a_wish) {
    seedling_state state = market(1);
    state.tuning.plants[SEEDLING_PLANT_CARROT].wanted = 0;
    pass(&state, NULL, 30.0f);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 0);
    state = market(1);
    state.ground.road = (seedling_road){0};
    pass(&state, NULL, 30.0f);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 0);
}

RB_TEST(seedling_rules, a_plant_given_is_unlocked) {
    seedling_state state = market(1);
    RB_EXPECT(seedling_give(&state, SEEDLING_PLANT_PUMPKIN, 2, 3));
    RB_EXPECT_EQ_UINT(state.seeds[SEEDLING_PLANT_PUMPKIN], 2);
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_PUMPKIN], 3);
    RB_EXPECT(state.unlocked[SEEDLING_PLANT_PUMPKIN]);
}

/* A sum that starts again from 0 would say that there is nothing to sell. */
RB_TEST(seedling_rules, no_more_is_given_than_can_be_counted) {
    seedling_state state = market(1);
    state.harvest[SEEDLING_PLANT_CARROT] = 1;
    RB_EXPECT(!seedling_give(&state, SEEDLING_PLANT_PUMPKIN, 1, UINT32_MAX));
    RB_EXPECT_EQ_UINT(state.seeds[SEEDLING_PLANT_PUMPKIN], 0);
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_PUMPKIN], 0);
    RB_EXPECT(!state.unlocked[SEEDLING_PLANT_PUMPKIN]);
    RB_EXPECT(seedling_give(&state, SEEDLING_PLANT_PUMPKIN, 0, UINT32_MAX - 1));
    RB_EXPECT(seedling_can_act(&state, STOCK));
}

/* A crowd faster than the road empties: the array's end is where it stops. */
RB_TEST(seedling_rules, no_more_customers_come_than_the_road_holds) {
    seedling_state state = market(1);
    state.tuning.customer_seconds = MARKET_DT;
    state.tuning.customer_look_seconds = 60.0f;
    pass(&state, NULL, 20.0f);
    RB_EXPECT_EQ_UINT(state.customer_count, SEEDLING_MAX_CUSTOMERS);
}

/* The same seed plays the same game, and who comes to buy moves no wild seed. */
RB_TEST(seedling_rules, customers_do_not_change_where_wild_seeds_appear) {
    static const char *const ROWS[] = {"mmmmmmmm", "mmmmmmmm"};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    seedling_tuning          tuning = market(1).tuning;
    seedling_state           quiet;
    seedling_state           busy;
    seedling_start(&quiet, &tuning, &ground, (rb_vec2){8.0f, 8.0f}, 5);
    ground.road = (seedling_road){.y = 24.0f, .from_x = 0.0f, .stall_x = 40.0f, .to_x = 96.0f};
    seedling_start(&busy, &tuning, &ground, (rb_vec2){8.0f, 8.0f}, 5);
    busy.stall_open = true;
    pass(&quiet, NULL, 45.0f);
    pass(&busy, NULL, 45.0f);
    RB_EXPECT(busy.customer_count > 0);
    for (u32 i = 0; i < ground.width * ground.height; ++i) {
        RB_EXPECT(quiet.ground.cells[i].wild == busy.ground.cells[i].wild);
    }
}
