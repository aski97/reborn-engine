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
    .can_doses = {3, 9, 20},
    .watered_seconds = 30.0f,
    .thirsty_seconds = 60.0f,
    .dying_seconds = 30.0f,
    .wild_seconds = 20.0f,
    .wild_most = 2,
    .better_tool_times = 1.0f,
    .sprinkler_seconds = 6.0f,
    .sprinkler_reach = 2,
    .stall = {{.shelf_room = 5, .customer_most = 1},
              {.shelf_room = 8, .customer_most = 1},
              {.shelf_room = 12, .customer_most = 1}},
    .plants = {[SEEDLING_PLANT_CARROT] = {.grow_seconds = 40.0f, .yield = 1, .start_seeds = 2},
               [SEEDLING_PLANT_TULIP] =
                   {.grow_seconds = 90.0f, .yield = 2, .start_seeds = 1, .unlock_price = 150},
               [SEEDLING_PLANT_PUMPKIN] = {.grow_seconds = 240.0f,
                                           .yield = 2,
                                           .unlock_price = 1200}},
};

#define EXPECT_AT(state, ex, ey) RB_EXPECT_VEC2_NEAR((state).farmer.position, ex, ey, 1e-3)

/*
 * `#` solid, `l` the land, `c` land in a lot still closed, `m` the meadow, `t` a tree of the wood
 * and `w` the well, both solid; every row as long as the first.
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

/* A tap chooses the cell to work; held, it is a walk. */
RB_TEST(seedling_rules, a_short_press_turns_on_the_spot) {
    seedling_state state = walled((rb_vec2){20.0f, 40.0f});
    state.tuning.turn_seconds = 3.5f * DT;
    walk(&state, 1.0f, 0.0f, 3);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_RIGHT);
    EXPECT_AT(state, 20.0f, 40.0f);
    RB_EXPECT_NEAR(state.farmer.walk_time, 0.0f, 0.0f);
    /* Let go, then the way it faces already: nothing to wait for. */
    walk(&state, 0.0f, 0.0f, 1);
    walk(&state, 1.0f, 0.0f, 1);
    EXPECT_AT(state, 21.2f, 40.0f);
    /* Walking, it turns without stopping. */
    walk(&state, 0.0f, 1.0f, 1);
    EXPECT_AT(state, 21.2f, 41.2f);
    /* Another way, held: what is left of the step that ends the wait is walked. */
    walk(&state, 0.0f, 0.0f, 1);
    walk(&state, -1.0f, 0.0f, 4);
    EXPECT_AT(state, 20.6f, 41.2f);
    /* A job is a stop, though the direction was held all along. */
    state.tuning.job_seconds[SEEDLING_ACTION_HOE] = 1.0f;
    state.ground.cells[2 * 6].place = SEEDLING_PLACE_LAND; /* in front */
    state.job = (seedling_job){.active = true, .action = {.type = SEEDLING_ACTION_HOE}};
    walk(&state, -1.0f, 0.0f, 1);
    state.job = (seedling_job){0};
    walk(&state, 0.0f, 1.0f, 3);
    RB_EXPECT(state.farmer.facing == SEEDLING_FACING_DOWN);
    EXPECT_AT(state, 20.6f, 41.2f);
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
RB_TEST(seedling_rules, a_corner_is_walked_round) {
    seedling_state state = walled((rb_vec2){46.0f, 12.0f});
    walk(&state, 0.0f, 1.0f, 2);
    /* 1 to the wall, 1.4 aside. */
    EXPECT_AT(state, 44.6f, 13.0f);
    walk(&state, 0.0f, 1.0f, 20);
    RB_EXPECT_NEAR(state.farmer.position.x, 43.0f, 1e-3f);
    RB_EXPECT(state.farmer.position.y > 30.0f);
    state = walled((rb_vec2){66.0f, 5.0f});
    walk(&state, 0.0f, 1.0f, 30);
    RB_EXPECT_NEAR(state.farmer.position.x, 69.0f, 1e-3f);
    /* Along the other axis, in one long step: 4 to the wall, 1 aside, 31 beside it. */
    state = walled((rb_vec2){39.0f, 14.0f});
    seedling_events events;
    seedling_step(&state, NULL, 0, &(seedling_controls){.walk = {1.0f, 0.0f}}, 0.5f, &events);
    EXPECT_AT(state, 74.0f, 13.0f);
}

/* Where the middle of the feet is stopped too, there is no way round. */
RB_TEST(seedling_rules, a_corner_with_no_way_round_it_holds) {
    static const char *const ROWS[] = {"#.#", "#..", "#.#"};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    seedling_state           state;
    /* The middle of the feet is over the wall on the right, which stops it. */
    seedling_start(&state, &TUNING, &ground, (rb_vec2){33.0f, 24.0f}, 1);
    walk(&state, 0.0f, 1.0f, 60);
    EXPECT_AT(state, 33.0f, 29.0f);
}

/* The well covers x from 16 to 32, y up to 16. */
RB_TEST(seedling_rules, what_is_used_is_worked_from_its_corner) {
    static const char *const ROWS[] = {".w.", "...", "..."};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    seedling_state           state;
    seedling_start(&state, &TUNING, &ground, (rb_vec2){14.0f, 30.0f}, 1);
    state.water = 0;
    /* Not touched yet: the cell ahead. */
    state.farmer.facing = SEEDLING_FACING_UP;
    RB_EXPECT_EQ_INT(seedling_front_spot(&state).x, 0);
    /* Three of the five units are before it: the farmer stays, and fills the can. */
    walk(&state, 0.0f, -1.0f, 30);
    EXPECT_AT(state, 14.0f, 19.0f);
    RB_EXPECT_EQ_INT(seedling_front_spot(&state).x, 1);
    RB_EXPECT_EQ_INT(seedling_front_spot(&state).y, 0);
    RB_EXPECT(seedling_can_act(&state, (seedling_action){.type = SEEDLING_ACTION_FILL}));
    /* Something to do ahead comes first. */
    state.ground.cells[0].wild = true;
    RB_EXPECT_EQ_INT(seedling_front_spot(&state).x, 0);
    state.ground.cells[0].wild = false;
    /* Barely before it, it is walked round. */
    state.farmer.position = (rb_vec2){12.5f, 30.0f};
    walk(&state, 0.0f, -1.0f, 30);
    EXPECT_AT(state, 11.0f, 3.0f);
    /* The pond of a lot for sale is not the farmer's to use. */
    state.farmer.position = (rb_vec2){14.0f, 19.0f};
    state.ground.cells[1].closed = true;
    RB_EXPECT_EQ_INT(seedling_front_spot(&state).x, 0);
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
    seedling_spot spot = seedling_front_spot(state);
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
    seedling_events  events;
    seedling_refusal refusal = seedling_get_refusal(state, action);
    if (seedling_can_act(state, action)) {
        return false;
    }
    seedling_step(state, &action, 1, &(seedling_controls){0}, 0.0f, &events);
    if (refusal == SEEDLING_REFUSAL_NONE) {
        return events.count == 0;
    }
    return events.count == 1 && events.items[0].type == SEEDLING_EVENT_REFUSED &&
           events.items[0].refusal == refusal;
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

/* ============================================================================
 * Sprinklers and wells
 * ========================================================================== */

static const seedling_action SPRINKLER = {.type = SEEDLING_ACTION_BUILD,
                                          .building = SEEDLING_BUILDING_SPRINKLER};
static const seedling_action WELL = {.type = SEEDLING_ACTION_BUILD,
                                     .building = SEEDLING_BUILDING_WELL};
static const seedling_action TAKE = {.type = SEEDLING_ACTION_TAKE};

/*
 * A field of 7x7, the farmer over its middle: the cell in front is 3, 3. The well at the top
 * left is 3 cells away from it, one too many.
 */
static seedling_state field(void) {
    static const char *const ROWS[] = {"wllllll", "lllllll", "lllllll", "lllllll",
                                       "lllllll", "lllllll", "lllllll"};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    seedling_state           state;
    seedling_start(&state, &TUNING, &ground, (rb_vec2){56.0f, 40.0f}, 1);
    state.buildings[SEEDLING_BUILDING_SPRINKLER] = 2;
    state.buildings[SEEDLING_BUILDING_WELL] = 1;
    return state;
}

static seedling_cell *cell_at(seedling_state *state, u32 x, u32 y) {
    return &state->ground.cells[y * state->ground.width + x];
}

RB_TEST(seedling_rules, a_building_takes_hoed_soil_with_nothing_in_it) {
    seedling_state state = field();
    RB_EXPECT(!seedling_is_place_for(&state, WELL));
    RB_EXPECT(act(&state, HOE, SEEDLING_EVENT_HOED));
    front(&state)->plant = SEEDLING_PLANT_CARROT;
    front(&state)->dead = true;
    RB_EXPECT(!seedling_is_place_for(&state, WELL));
    *front(&state) = (seedling_cell){.place = SEEDLING_PLACE_LAND, .hoed = true};
    RB_EXPECT(act(&state, WELL, SEEDLING_EVENT_BUILT));
    RB_EXPECT_EQ_UINT(state.buildings[SEEDLING_BUILDING_WELL], 0);
    RB_EXPECT(front(&state)->building == SEEDLING_BUILDING_WELL);
    RB_EXPECT(!seedling_is_place_for(&state, SPRINKLER));
    RB_EXPECT(!seedling_is_place_for(&state, CARROT) && !seedling_is_place_for(&state, HOE));
}

RB_TEST(seedling_rules, what_was_built_is_taken_back_and_leaves_the_soil_hoed) {
    seedling_state state = field();
    front(&state)->hoed = true;
    RB_EXPECT(!seedling_is_place_for(&state, TAKE));
    RB_EXPECT(act(&state, WELL, SEEDLING_EVENT_BUILT));
    RB_EXPECT(act(&state, TAKE, SEEDLING_EVENT_TAKEN));
    RB_EXPECT_EQ_UINT(state.buildings[SEEDLING_BUILDING_WELL], 1);
    RB_EXPECT(front(&state)->building == SEEDLING_BUILDING_NONE);
    RB_EXPECT(seedling_can_act(&state, CARROT));
    /* What the farmer does not carry is not even asked for. */
    state.buildings[SEEDLING_BUILDING_WELL] = 0;
    RB_EXPECT(!seedling_is_place_for(&state, WELL) && refused(&state, WELL));
}

RB_TEST(seedling_rules, a_well_built_fills_the_can_and_stops_the_farmer) {
    seedling_state state = field();
    front(&state)->hoed = true;
    state.water = 0;
    RB_EXPECT(!seedling_is_place_for(&state, FILL));
    RB_EXPECT(act(&state, WELL, SEEDLING_EVENT_BUILT));
    RB_EXPECT(act(&state, FILL, SEEDLING_EVENT_FILLED));
    RB_EXPECT_EQ_UINT(state.water, 3);
    RB_EXPECT(seedling_get_refusal(&state, FILL) == SEEDLING_REFUSAL_FULL_CAN);
    walk(&state, 0.0f, 1.0f, 60);
    EXPECT_AT(state, 56.0f, 45.0f);
    /* A sprinkler is walked over. */
    RB_EXPECT(act(&state, TAKE, SEEDLING_EVENT_TAKEN));
    front(&state)->building = SEEDLING_BUILDING_SPRINKLER;
    walk(&state, 0.0f, 1.0f, 60);
    RB_EXPECT(state.farmer.position.y > 64.0f);
}

/* Built where the feet already are, it is not walked through: the farmer steps back from it. */
RB_TEST(seedling_rules, a_well_is_solid_for_who_builds_it_close) {
    const struct {
        rb_vec2 way;
        rb_vec2 stops;
    } cases[] = {{{1.0f, 0.0f}, {59.0f, 40.0f}},
                 {{-1.0f, 0.0f}, {53.0f, 40.0f}},
                 {{0.0f, 1.0f}, {56.0f, 45.0f}},
                 {{0.0f, -1.0f}, {56.0f, 35.0f}}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        for (u32 steps = 0; steps < 8; ++steps) {
            seedling_state state = field();
            state.farmer.position = (rb_vec2){56.0f, 40.0f};
            walk(&state, cases[i].way.x * 0.01f, cases[i].way.y * 0.01f, 1); /* it turns */
            state.farmer.position =
                rb_vec2_add((rb_vec2){56.0f, 40.0f}, rb_vec2_scale(cases[i].way, (f32)steps));
            front(&state)->hoed = true;
            RB_EXPECT(act(&state, WELL, SEEDLING_EVENT_BUILT));
            walk(&state, cases[i].way.x, cases[i].way.y, 60);
            EXPECT_AT(state, cases[i].stops.x, cases[i].stops.y);
        }
    }
}

/* The reach is of 2 cells on both axes: a corner counts as a side. */
RB_TEST(seedling_rules, a_sprinkler_needs_water_near) {
    seedling_state state = field();
    front(&state)->hoed = true;
    RB_EXPECT(seedling_get_refusal(&state, SPRINKLER) == SEEDLING_REFUSAL_FAR_FROM_WATER);
    RB_EXPECT(seedling_refusal_is_lack(SEEDLING_REFUSAL_FAR_FROM_WATER) &&
              refused(&state, SPRINKLER));
    RB_EXPECT_EQ_UINT(state.buildings[SEEDLING_BUILDING_SPRINKLER], 2);
    RB_EXPECT(seedling_has_water_near(&state, (seedling_spot){2, 2}));
    RB_EXPECT(!seedling_has_water_near(&state, (seedling_spot){3, 0}));
    cell_at(&state, 5, 5)->building = SEEDLING_BUILDING_WELL;
    RB_EXPECT(act(&state, SPRINKLER, SEEDLING_EVENT_BUILT));
    /* Behind the fence of a lot for sale it is not the farmer's water. */
    cell_at(&state, 5, 5)->closed = true;
    RB_EXPECT(!seedling_has_water_near(&state, (seedling_spot){3, 3}));
}

/* Eight around it, and no farther: they are watered at once, together. */
RB_TEST(seedling_rules, a_sprinkler_waters_the_cells_around_it) {
    seedling_state state = field();
    for (u32 i = 1; i < 49; ++i) {
        state.ground.cells[i].hoed = true;
        state.ground.cells[i].plant = SEEDLING_PLANT_PUMPKIN;
        state.ground.cells[i].dry = 30.0f;
    }
    *cell_at(&state, 2, 2) = (seedling_cell){
        .place = SEEDLING_PLACE_LAND, .hoed = true, .building = SEEDLING_BUILDING_SPRINKLER};
    cell_at(&state, 1, 1)->closed = true;
    cell_at(&state, 3, 3)->dead = true;
    RB_EXPECT_EQ_UINT(wait(&state, 5, SEEDLING_EVENT_SPRINKLED), 0);
    RB_EXPECT_EQ_UINT(wait(&state, 2, SEEDLING_EVENT_SPRINKLED), 1);
    for (u32 y = 0; y < 7; ++y) {
        for (u32 x = 0; x < 7; ++x) {
            bool around = x >= 1 && x <= 3 && y >= 1 && y <= 3 && !(x == 2 && y == 2) &&
                          !(x == 1 && y == 1) && !(x == 3 && y == 3);
            RB_EXPECT(around == (cell_at(&state, x, y)->plant != SEEDLING_PLANT_NONE &&
                                 cell_at(&state, x, y)->dry < 2.0f));
        }
    }
}

/* Never touched by the can, in the time it takes and the first wait for the sprinkler. */
RB_TEST(seedling_rules, by_a_sprinkler_a_plant_grows_alone_until_its_water_goes) {
    seedling_state state = field();
    cell_at(&state, 4, 3)->building = SEEDLING_BUILDING_SPRINKLER;
    cell_at(&state, 6, 3)->building = SEEDLING_BUILDING_WELL;
    front(&state)->hoed = true;
    RB_EXPECT(act(&state, CARROT, SEEDLING_EVENT_PLANTED));
    RB_EXPECT_EQ_UINT(wait(&state, 47, SEEDLING_EVENT_RIPENED), 1);
    RB_EXPECT(act(&state, GATHER, SEEDLING_EVENT_HARVESTED));
    RB_EXPECT(act(&state, CARROT, SEEDLING_EVENT_PLANTED));
    wait(&state, 10, SEEDLING_EVENT_SPRINKLED);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_GROWING);
    cell_at(&state, 6, 3)->building = SEEDLING_BUILDING_NONE;
    RB_EXPECT_EQ_UINT(wait(&state, 31, SEEDLING_EVENT_SPRINKLED), 0);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_THIRSTY);
}

/* ============================================================================
 * What is missing
 * ========================================================================== */

/* What has run out: the cell is still the one for it, as a menu shows. */
RB_TEST(seedling_rules, a_cell_is_for_an_action_even_when_something_is_missing) {
    seedling_state state = farm();
    RB_EXPECT(!seedling_is_place_for(&state, CARROT));
    RB_EXPECT(act(&state, HOE, SEEDLING_EVENT_HOED));
    state.seeds[SEEDLING_PLANT_CARROT] = 0;
    RB_EXPECT(seedling_is_place_for(&state, CARROT) && !seedling_can_act(&state, CARROT));
    RB_EXPECT(seedling_get_refusal(&state, CARROT) == SEEDLING_REFUSAL_SEEDS);
    RB_EXPECT(refused(&state, CARROT));
    RB_EXPECT(!seedling_is_place_for(&state, HOE));
    front(&state)->plant = SEEDLING_PLANT_CARROT;
    /* Wet, it lacks nothing, whatever is in the can. */
    state.water = 0;
    RB_EXPECT(seedling_is_place_for(&state, WATER) && !seedling_can_act(&state, WATER));
    RB_EXPECT(seedling_get_refusal(&state, WATER) == SEEDLING_REFUSAL_WATERED);
    RB_EXPECT(!seedling_refusal_is_lack(SEEDLING_REFUSAL_WATERED));
    front(&state)->dry = TUNING.watered_seconds;
    RB_EXPECT(seedling_is_place_for(&state, WATER) && !seedling_can_act(&state, WATER));
    RB_EXPECT(seedling_get_refusal(&state, WATER) == SEEDLING_REFUSAL_WATER);
    RB_EXPECT(refused(&state, WATER));
    RB_EXPECT(seedling_get_refusal(&state, HOE) == SEEDLING_REFUSAL_NONE); /* not a cell for it */
    front(&state)->plant = SEEDLING_PLANT_NONE;
    front(&state)->place = SEEDLING_PLACE_WELL;
    state.water = TUNING.can_doses[0];
    RB_EXPECT(!seedling_is_place_for(&state, WATER));
    RB_EXPECT(seedling_is_place_for(&state, FILL) && !seedling_can_act(&state, FILL));
    /* A full can lacks nothing. */
    RB_EXPECT(seedling_get_refusal(&state, FILL) == SEEDLING_REFUSAL_FULL_CAN);
    RB_EXPECT(!seedling_refusal_is_lack(SEEDLING_REFUSAL_FULL_CAN));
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
        seedling_state at = farm();
        at.farmer.facing = cases[i].facing;
        seedling_spot spot = seedling_front_spot(&at);
        RB_EXPECT_EQ_INT(spot.x, cases[i].spot.x);
        RB_EXPECT_EQ_INT(spot.y, cases[i].spot.y);
    }
    /* At the garden's edge there is no cell, and nothing to do. */
    seedling_state state = farm();
    state.farmer = (seedling_farmer){.position = {5.0f, 40.0f}, .facing = SEEDLING_FACING_LEFT};
    RB_EXPECT_EQ_INT(seedling_front_spot(&state).x, -1);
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
        RB_EXPECT(refused(&state, WATER)); /* wet: no water is spent on it */
        RB_EXPECT_EQ_UINT(state.water, 2 - i);
        front(&state)->dry = TUNING.watered_seconds;
    }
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
    RB_EXPECT(refused(&state, WATER));
    wait(&state, 11, SEEDLING_EVENT_RIPENED);
    RB_EXPECT(act(&state, WATER, SEEDLING_EVENT_WATERED));
    RB_EXPECT_EQ_UINT(wait(&state, 21, SEEDLING_EVENT_RIPENED), 1);
    RB_EXPECT_EQ_UINT(wait(&state, 300, SEEDLING_EVENT_DIED), 0);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_RIPE);
    RB_EXPECT(refused(&state, WATER));
    RB_EXPECT(act(&state, GATHER, SEEDLING_EVENT_HARVESTED));
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_CARROT], 1);
    RB_EXPECT_EQ_UINT(state.gathered[SEEDLING_PLANT_CARROT], 1);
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
    RB_EXPECT_EQ_UINT(state.gathered[SEEDLING_PLANT_CARROT], 0);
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

/* A tulip gives two, which are lost past the most there can be. */
RB_TEST(seedling_rules, a_ripe_plant_gives_its_pieces) {
    seedling_state  state = farm();
    seedling_events events;
    for (u32 i = 0; i < 2; ++i) {
        *front(&state) =
            (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP, .grown = 1.0f};
        seedling_step(&state, &GATHER, 1, &(seedling_controls){0}, 0.0f, &events);
        RB_REQUIRE_EQ_UINT(events.count, 1);
        RB_EXPECT_EQ_UINT(events.items[0].count, 2);
        RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_TULIP], i == 0 ? 2 : SEEDLING_MOST);
        state.harvest[SEEDLING_PLANT_TULIP] = SEEDLING_MOST - 1;
    }
}

/* ============================================================================
 * Wide cans
 * ========================================================================== */

/* Seven carrots in a row, dry; the farmer above the middle one, or at the left of a column. */
static seedling_state bed(u32 can, bool column) {
    static const char *const ROW[] = {".......", "lllllll"};
    static const char *const COLUMN[] = {".l", ".l", ".l", ".l", ".l", ".l", ".l"};
    seedling_ground          ground =
        column ? garden(COLUMN, RB_ARRAY_COUNT(COLUMN)) : garden(ROW, RB_ARRAY_COUNT(ROW));
    for (u32 i = 0; i < ground.width * ground.height; ++i) {
        if (ground.cells[i].place == SEEDLING_PLACE_LAND) {
            ground.cells[i] = (seedling_cell){.place = SEEDLING_PLACE_LAND,
                                              .hoed = true,
                                              .plant = SEEDLING_PLANT_CARROT,
                                              .dry = 50.0f};
        }
    }
    seedling_state state;
    seedling_start(&state, &TUNING, &ground,
                   column ? (rb_vec2){8.0f, 56.0f} : (rb_vec2){56.0f, 8.0f}, 1);
    state.farmer.facing = column ? SEEDLING_FACING_RIGHT : SEEDLING_FACING_DOWN;
    state.tools[SEEDLING_TOOL_CAN] = can;
    state.water = seedling_can_room(&state);
    return state;
}

static u32 wet(const seedling_state *state) {
    u32 count = 0;
    for (u32 i = 0; i < state->ground.width * state->ground.height; ++i) {
        const seedling_cell *cell = &state->ground.cells[i];
        count += cell->plant != SEEDLING_PLANT_NONE && cell->dry == 0.0f ? 1u : 0u;
    }
    return count;
}

/* One dose a plant, across the way the farmer faces. */
RB_TEST(seedling_rules, a_better_can_waters_the_plants_beside_too) {
    for (u32 can = 1; can <= 3; ++can) {
        for (u32 column = 0; column < 2; ++column) {
            seedling_state state = bed(can, column == 1);
            RB_EXPECT_EQ_UINT(state.water, TUNING.can_doses[can - 1]);
            RB_EXPECT(act(&state, WATER, SEEDLING_EVENT_WATERED));
            RB_EXPECT_EQ_UINT(wet(&state), 2 * can - 1);
            RB_EXPECT_EQ_UINT(state.water, TUNING.can_doses[can - 1] - (2 * can - 1));
            /* The middle of the seven, and as many on each side. */
            u32 last = 3 + can - 1;
            u32 at = column == 1 ? last * 2 + 1 : 7 + last;
            RB_EXPECT_NEAR(state.ground.cells[at].dry, 0.0f, 0.0f);
        }
    }
}

RB_TEST(seedling_rules, the_doses_go_to_the_nearest_plants_that_drink) {
    seedling_spot  spots[SEEDLING_MAX_WATERED];
    seedling_state state = bed(3, false);
    state.ground.cells[7 + 2].grown = 1.0f; /* ripe */
    state.ground.cells[7 + 4].dead = true;
    RB_EXPECT_EQ_UINT(seedling_get_watered(&state, spots), 3);
    state.water = 2;
    RB_EXPECT_EQ_UINT(seedling_get_watered(&state, spots), 2);
    RB_EXPECT_EQ_INT(spots[0].x, 3);
    RB_EXPECT(spots[1].x == 1 || spots[1].x == 5);
    /* The one in front is wet: those beside it drink all the same. */
    state.ground.cells[7 + 3].dry = 0.0f;
    RB_EXPECT_EQ_UINT(seedling_get_watered(&state, spots), 2);
    RB_EXPECT(spots[0].x != 3 && spots[1].x != 3);
    /* Nothing in front that grows: no reason to spend on what is beside. */
    state.ground.cells[7 + 3].grown = 1.0f;
    RB_EXPECT_EQ_UINT(seedling_get_watered(&state, spots), 0);
    RB_EXPECT(refused(&state, WATER));
}

RB_TEST(seedling_rules, the_can_is_filled_as_much_as_its_level_holds) {
    seedling_state state = farm();
    state.farmer.facing = SEEDLING_FACING_UP;
    state.tools[SEEDLING_TOOL_CAN] = 2;
    RB_EXPECT(act(&state, FILL, SEEDLING_EVENT_FILLED));
    RB_EXPECT_EQ_UINT(state.water, 9);
}

/* ============================================================================
 * Lots
 * ========================================================================== */

static const seedling_action BUY = {.type = SEEDLING_ACTION_BUY};

/* Lots of 2x2 around the farmer's, at the right, the left and below, each more than the last. */
static seedling_state lots(void) {
    static const char *const ROWS[] = {"ccllcc", "ccllcc", "..cc..", "..cc.."};
    seedling_ground          ground = garden(ROWS, RB_ARRAY_COUNT(ROWS));
    ground.land = (seedling_land){.first = {2, 0}, .width = 2, .height = 2};
    seedling_tuning tuning = TUNING;
    tuning.lot_price = 100;
    tuning.lot_times = 1.5f;
    seedling_state state;
    seedling_start(&state, &tuning, &ground, (rb_vec2){56.0f, 8.0f}, 1);
    state.farmer.facing = SEEDLING_FACING_RIGHT;
    return state;
}

RB_TEST(seedling_rules, a_cell_is_in_a_lot_of_the_grid_from_the_land) {
    seedling_state state = lots();
    const struct {
        seedling_spot spot;
        seedling_spot lot;
    } cases[] = {{{2, 0}, {0, 0}},  {{3, 1}, {0, 0}},   {{4, 1}, {1, 0}}, {{1, 1}, {-1, 0}},
                 {{0, 0}, {-1, 0}}, {{-1, 0}, {-2, 0}}, {{2, 3}, {0, 1}}, {{2, -1}, {0, -1}}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        seedling_spot lot = seedling_lot_at(&state.ground, cases[i].spot);
        RB_EXPECT_EQ_INT(lot.x, cases[i].lot.x);
        RB_EXPECT_EQ_INT(lot.y, cases[i].lot.y);
    }
}

RB_TEST(seedling_rules, a_lot_is_bought_whole_and_alone) {
    seedling_state state = lots();
    RB_EXPECT(seedling_get_refusal(&state, BUY) == SEEDLING_REFUSAL_MONEY);
    state.money = 99;
    RB_EXPECT(refused(&state, BUY));
    state.money = 260;
    front(&state)->obstacle = SEEDLING_OBSTACLE_BOULDER;
    RB_EXPECT(act(&state, BUY, SEEDLING_EVENT_BOUGHT));
    RB_EXPECT_EQ_UINT(state.money, 160);
    const seedling_cell *cells = state.ground.cells;
    RB_EXPECT(!cells[4].closed && !cells[5].closed && !cells[10].closed && !cells[11].closed);
    RB_EXPECT(cells[1].closed && cells[14].closed);
    RB_EXPECT(cells[4].obstacle == SEEDLING_OBSTACLE_BOULDER);
    RB_EXPECT(!seedling_is_place_for(&state, BUY)); /* it is the farmer's */
    RB_EXPECT_EQ_UINT(seedling_lot_price(&state), 150);
    state.farmer = (seedling_farmer){.position = {40.0f, 24.0f}, .facing = SEEDLING_FACING_DOWN};
    RB_EXPECT(act(&state, BUY, SEEDLING_EVENT_BOUGHT));
    RB_EXPECT_EQ_UINT(state.money, 10);
    RB_EXPECT_EQ_UINT(seedling_lot_price(&state), 225);
    state.farmer = (seedling_farmer){.position = {40.0f, 8.0f}, .facing = SEEDLING_FACING_LEFT};
    state.money = 225; /* no more than it costs */
    RB_EXPECT(act(&state, BUY, SEEDLING_EVENT_BOUGHT));
    RB_EXPECT_EQ_UINT(state.money, 0);
    RB_EXPECT_EQ_UINT(seedling_lot_price(&state), 338); /* 337.5 */
    /* However many there will be, never more than one can have. */
    state.lots_bought = 1000;
    RB_EXPECT_EQ_UINT(seedling_lot_price(&state), SEEDLING_MOST);
}

/* Told only of ground, or trees, that would be worked if they were the farmer's. */
RB_TEST(seedling_rules, what_is_not_the_farmers_is_refused_with_the_reason) {
    const struct {
        const char      *front;
        seedling_action  action;
        seedling_refusal refusal;
    } cases[] = {{"m", HOE, SEEDLING_REFUSAL_LAND},  {".", HOE, SEEDLING_REFUSAL_LAND},
                 {"t", HOE, SEEDLING_REFUSAL_LAND},  {"c", HOE, SEEDLING_REFUSAL_NONE},
                 {"#", HOE, SEEDLING_REFUSAL_NONE},  {"w", HOE, SEEDLING_REFUSAL_NONE},
                 {"l", HOE, SEEDLING_REFUSAL_NONE},  {"w", FILL, SEEDLING_REFUSAL_FULL_CAN},
                 {"m", FILL, SEEDLING_REFUSAL_NONE}, {"l", CARROT, SEEDLING_REFUSAL_NONE}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        const char *const rows[] = {".", cases[i].front};
        seedling_ground   ground = garden(rows, RB_ARRAY_COUNT(rows));
        seedling_state    state;
        seedling_start(&state, &TUNING, &ground, (rb_vec2){8.0f, 8.0f}, 1);
        RB_EXPECT(seedling_get_refusal(&state, cases[i].action) == cases[i].refusal);
        RB_EXPECT(cases[i].refusal == SEEDLING_REFUSAL_NONE || refused(&state, cases[i].action));
        /* Past the garden's edge there is nothing to tell. */
        state.farmer.facing = SEEDLING_FACING_UP;
        RB_EXPECT(seedling_get_refusal(&state, cases[i].action) == SEEDLING_REFUSAL_NONE);
    }
}

/* A tree on the land: its cell is not soil. */
RB_TEST(seedling_rules, what_is_solid_is_not_hoed) {
    seedling_state state = farm();
    front(&state)->solid = true;
    RB_EXPECT(refused(&state, HOE));
}

/* A lot for sale at the farmer's right: seen, never entered nor worked, until it is bought. */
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
            RB_EXPECT(seedling_get_refusal(&state, clear) == SEEDLING_REFUSAL_TOOL);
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
RB_TEST(seedling_rules, each_tool_has_its_own_levels) {
    RB_EXPECT_EQ_UINT(seedling_tool_top_level(SEEDLING_TOOL_CAN), 3);
    RB_EXPECT_EQ_UINT(seedling_tool_top_level(SEEDLING_TOOL_HANDS), 0);
    RB_EXPECT_EQ_UINT(seedling_tool_top_level(SEEDLING_TOOL_AXE), 2);
    RB_EXPECT_EQ_UINT(seedling_tool_top_level(SEEDLING_TOOL_PICKAXE), 2);
    RB_EXPECT_EQ_UINT(seedling_tool_top_level(SEEDLING_TOOL_SCYTHE), 1);
}

RB_TEST(seedling_rules, a_tool_is_set_to_a_level_it_has) {
    seedling_state state = farm();
    state.tuning.can_doses[0] = 4;
    state.tuning.can_doses[1] = 9;
    RB_EXPECT(seedling_set_tool(&state, SEEDLING_TOOL_CAN, 2));
    state.water = 9;
    RB_EXPECT(!seedling_set_tool(&state, SEEDLING_TOOL_CAN, 0)); /* never without one */
    RB_EXPECT(!seedling_set_tool(&state, SEEDLING_TOOL_CAN, 4));
    RB_EXPECT_EQ_UINT(state.tools[SEEDLING_TOOL_CAN], 2);
    RB_EXPECT(seedling_set_tool(&state, SEEDLING_TOOL_CAN, 1));
    RB_EXPECT_EQ_UINT(state.water, 4); /* what it does not hold is lost */
    RB_EXPECT(seedling_set_tool(&state, SEEDLING_TOOL_AXE, 2));
    RB_EXPECT(seedling_set_tool(&state, SEEDLING_TOOL_AXE, 0));
    RB_EXPECT_EQ_UINT(state.tools[SEEDLING_TOOL_AXE], 0);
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
    slower.can_doses[0] = 1;
    seedling_retune(&state, &slower);
    RB_EXPECT_NEAR(front(&state)->grown, 0.5f, 1e-3f);
    RB_EXPECT(seedling_get_condition(&state.tuning, &cells[6]) == SEEDLING_CONDITION_RIPE);
    RB_EXPECT(seedling_get_condition(&state.tuning, &cells[8]) == SEEDLING_CONDITION_DEAD);
    RB_EXPECT_EQ_UINT(state.water, 1);
    wait(&state, 8, SEEDLING_EVENT_RIPENED);
    RB_EXPECT_NEAR(front(&state)->grown, 0.6f, 1e-3f);
}

/* A watering that lasts longer from now on waters no plant: who was thirsty or dying still is. */
RB_TEST(seedling_rules, other_numbers_water_no_plant) {
    seedling_state state = planted();
    seedling_cell *cells = state.ground.cells;
    cells[6] = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP, .dry = 100.0f};
    cells[8] = (seedling_cell){.hoed = true, .plant = SEEDLING_PLANT_TULIP, .dry = 10.0f};
    seedling_tuning longer = TUNING;
    longer.watered_seconds = 300.0f;
    seedling_retune(&state, &longer);
    RB_EXPECT(condition(&state) == SEEDLING_CONDITION_THIRSTY);
    RB_EXPECT(seedling_get_condition(&state.tuning, &cells[6]) == SEEDLING_CONDITION_DYING);
    /* The one still watered has as large a part of it left. */
    RB_EXPECT(seedling_get_condition(&state.tuning, &cells[8]) == SEEDLING_CONDITION_GROWING);
    RB_EXPECT_NEAR(cells[8].dry, 10.0f / TUNING.watered_seconds * 300.0f, 1e-3f);
}

RB_TEST(seedling_rules, a_garden_left_has_nobody_on_the_road_nor_a_job) {
    seedling_state state = planted();
    state.job = (seedling_job){.active = true, .time = 0.1f};
    state.farmer.walk_time = 0.3f;
    state.customer_count = 2;
    seedling_settle(&state);
    RB_EXPECT(!state.job.active);
    RB_EXPECT_NEAR(state.farmer.walk_time, 0.0f, 0.0f);
    RB_EXPECT_EQ_UINT(state.customer_count, 0);
    RB_EXPECT(front(&state)->plant != SEEDLING_PLANT_NONE);
}

/* What a save keeps of a plant, whatever the numbers are when it is read. */
RB_TEST(seedling_rules, a_condition_is_set_as_far_as_it_was) {
    static const seedling_condition PASSING[] = {
        SEEDLING_CONDITION_GROWING, SEEDLING_CONDITION_THIRSTY, SEEDLING_CONDITION_DYING};
    static const f32 PARTS[] = {0.0f, 0.25f, 0.99f};
    seedling_cell    cell = {.hoed = true, .plant = SEEDLING_PLANT_CARROT, .grown = 0.5f};
    for (u32 i = 0; i < RB_ARRAY_COUNT(PASSING); ++i) {
        for (u32 part = 0; part < RB_ARRAY_COUNT(PARTS); ++part) {
            seedling_set_condition(&TUNING, &cell, PASSING[i], PARTS[part]);
            RB_EXPECT(seedling_get_condition(&TUNING, &cell) == PASSING[i]);
            RB_EXPECT_NEAR(seedling_get_condition_part(&TUNING, &cell), PARTS[part], 1e-4f);
        }
        /* Whole, it is about to end: not the next one yet. */
        seedling_set_condition(&TUNING, &cell, PASSING[i], 1.0f);
        RB_EXPECT(seedling_get_condition(&TUNING, &cell) == PASSING[i]);
    }
    seedling_set_condition(&TUNING, &cell, SEEDLING_CONDITION_DEAD, 0.0f);
    RB_EXPECT(cell.dead);
    RB_EXPECT_NEAR(seedling_get_condition_part(&TUNING, &cell), 0.0f, 0.0f);
    seedling_set_condition(&TUNING, &cell, SEEDLING_CONDITION_RIPE, 0.0f);
    RB_EXPECT(seedling_get_condition(&TUNING, &cell) == SEEDLING_CONDITION_RIPE);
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

/* What stands behind the fence is not cleared with it. */
RB_TEST(seedling_rules, a_lot_is_bought_at_once_whatever_is_in_it) {
    seedling_state state = lots();
    state.money = 100;
    state.tuning.clear_seconds[SEEDLING_OBSTACLE_TREE] = 3.0f;
    front(&state)->obstacle = SEEDLING_OBSTACLE_TREE;
    RB_EXPECT_EQ_UINT(work(&state, &BUY, 0.0f, 0.0f), 1);
    RB_EXPECT(!state.job.active && !front(&state)->closed);
}

/* What only a better tool can do is not sooner with it: that is the time it takes. */
RB_TEST(seedling_rules, a_better_tool_is_faster_on_what_the_first_clears) {
    const seedling_action chop = {.type = SEEDLING_ACTION_CHOP};
    seedling_state        state = working();
    state.tuning.clear_seconds[SEEDLING_OBSTACLE_TREE] = 0.5f;
    state.tuning.clear_seconds[SEEDLING_OBSTACLE_TRUNK] = 0.5f;
    state.tuning.better_tool_times = 0.5f;
    const struct {
        seedling_obstacle obstacle;
        u32               axe;
        f32               seconds;
    } cases[] = {{SEEDLING_OBSTACLE_TREE, 1, 0.5f},
                 {SEEDLING_OBSTACLE_TREE, 2, 0.25f},
                 {SEEDLING_OBSTACLE_TRUNK, 2, 0.5f}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        front(&state)->obstacle = cases[i].obstacle;
        state.tools[SEEDLING_TOOL_AXE] = cases[i].axe;
        work(&state, &chop, 0.0f, 0.0f);
        RB_EXPECT_NEAR(seedling_job_seconds(&state), cases[i].seconds, 0.0f);
        press(&state, NULL, 0.0f, 0.0f);
    }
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
    tuning.stall[0].customer_seconds = 10.0f;
    tuning.stall[1].customer_seconds = 5.0f;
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

/* So many seconds. Returns the last event there was. */
static seedling_event pass(seedling_state *state, f32 seconds) {
    const seedling_controls still = {0};
    static seedling_events  events; /* too large for the stack */
    seedling_event          last = {.type = SEEDLING_EVENT_APPEARED};
    for (f32 at = 0.0f; at < seconds; at += MARKET_DT) {
        seedling_step(state, NULL, 0, &still, MARKET_DT, &events);
        last = events.count > 0 ? events.items[events.count - 1] : last;
    }
    return last;
}

RB_TEST(seedling_rules, a_customer_comes_buys_a_piece_and_goes) {
    seedling_state state = market(1);
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    pass(&state, 9.75f);
    RB_EXPECT_EQ_UINT(state.customer_count, 0);
    pass(&state, MARKET_DT);
    RB_REQUIRE(state.customer_count == 1);
    const seedling_customer *customer = &state.customers[0];
    RB_EXPECT(customer->wants == SEEDLING_PLANT_CARROT);
    RB_EXPECT(customer->phase == SEEDLING_CUSTOMER_PHASE_COMING);
    RB_EXPECT_EQ_UINT(customer->id, 0);
    pass(&state, 2.25f);
    RB_EXPECT(customer->phase == SEEDLING_CUSTOMER_PHASE_LOOKING);
    RB_EXPECT_NEAR(customer->x, 40.0f, 0.0f);
    RB_EXPECT_EQ_UINT(state.money, 0);
    seedling_event sold = pass(&state, 1.0f);
    RB_EXPECT(sold.type == SEEDLING_EVENT_SOLD && sold.plant == SEEDLING_PLANT_CARROT);
    RB_EXPECT(sold.spot.x == 2 && sold.spot.y == 1);
    RB_EXPECT(customer->phase == SEEDLING_CUSTOMER_PHASE_LEAVING);
    RB_EXPECT(customer->outcome == SEEDLING_OUTCOME_SERVED && state.stall_open);
    RB_EXPECT_EQ_UINT(customer->bought, 1);
    RB_EXPECT_EQ_UINT(customer->paid, 12);
    RB_EXPECT_EQ_UINT(sold.coins, 12);
    RB_EXPECT_EQ_UINT(state.money, 12);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 1);
    /* 56 units to the end of the road. */
    pass(&state, 3.25f);
    RB_EXPECT_EQ_UINT(state.customer_count, 1);
    RB_EXPECT_EQ_UINT(state.customers[0].id, 0);
    pass(&state, MARKET_DT);
    RB_EXPECT_EQ_UINT(state.customer_count, 0);
}

/* A step takes it past the stop, 4 units long: it stands there all the same. */
RB_TEST(seedling_rules, a_customer_stops_at_the_stall_and_not_past_it) {
    seedling_state state = market(1);
    state.ground.road.stall_x = 41.0f;
    pass(&state, 12.75f);
    RB_REQUIRE(state.customer_count == 1);
    RB_EXPECT(state.customers[0].phase == SEEDLING_CUSTOMER_PHASE_LOOKING);
    RB_EXPECT_NEAR(state.customers[0].x, 41.0f, 0.0f);
}

/* A pumpkin is no carrot: the customer goes, and nothing is lost by it. */
RB_TEST(seedling_rules, a_customer_takes_nothing_else_than_what_it_wants) {
    seedling_state state = market(1);
    state.shelves[SEEDLING_PLANT_PUMPKIN] = 1;
    seedling_event missed = pass(&state, 13.25f);
    RB_EXPECT(missed.type == SEEDLING_EVENT_MISSED && missed.plant == SEEDLING_PLANT_CARROT);
    RB_EXPECT(state.customers[0].outcome == SEEDLING_OUTCOME_MISSED && state.stall_open);
    RB_EXPECT_EQ_UINT(state.money, 0);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_PUMPKIN], 1);
}

/* A larger stall draws who wants more. */
RB_TEST(seedling_rules, how_many_pieces_are_wanted_depends_on_the_stall) {
    for (u32 level = 0; level < SEEDLING_STALL_LEVELS; ++level) {
        seedling_state state = market(3);
        state.stall_level = level;
        u32 most = 0;
        for (u32 i = 0; i < SEEDLING_STALL_LEVELS; ++i) {
            state.tuning.stall[i].customer_most = 1 + 2 * i;
            state.tuning.stall[i].customer_seconds = state.tuning.stall[0].customer_seconds;
        }
        for (u32 i = 0; i < 100; ++i) {
            state.shelves[SEEDLING_PLANT_CARROT] = 100;
            seedling_event sold = pass(&state, 10.0f);
            most = sold.type == SEEDLING_EVENT_SOLD && sold.count > most ? sold.count : most;
        }
        RB_EXPECT_EQ_UINT(most, 1 + 2 * level);
    }
}

/* From one to the most, all as often; and as many as there are, when they are fewer. */
RB_TEST(seedling_rules, a_customer_buys_some_pieces_or_what_there_is) {
    seedling_state state = market(3);
    state.tuning.stall[0].customer_most = 3;
    u32 asked[4] = {0};
    for (u32 i = 0; i < 300; ++i) {
        state.shelves[SEEDLING_PLANT_CARROT] = 100;
        seedling_event sold = pass(&state, 10.0f);
        if (sold.type == SEEDLING_EVENT_SOLD) {
            RB_REQUIRE(sold.count >= 1 && sold.count <= 3);
            ++asked[sold.count];
        }
    }
    RB_EXPECT(asked[1] > 60 && asked[2] > 60 && asked[3] > 60);
    state = market(1);
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    pass(&state, 11.0f);
    state.customers[0].count = 3;
    RB_EXPECT(pass(&state, 2.25f).type == SEEDLING_EVENT_CLOSED);
    RB_EXPECT_EQ_UINT(state.money, 24);
    RB_EXPECT(state.customers[0].outcome == SEEDLING_OUTCOME_SERVED);
}

RB_TEST(seedling_rules, a_larger_stall_has_more_customers) {
    seedling_state state = market(1);
    state.stall_level = 1;
    pass(&state, 20.0f);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 4);
}

RB_TEST(seedling_rules, the_stall_closes_with_the_last_piece_sold) {
    seedling_state state = market(1);
    state.shelves[SEEDLING_PLANT_CARROT] = 1;
    RB_EXPECT(pass(&state, 13.25f).type == SEEDLING_EVENT_CLOSED);
    RB_EXPECT(!state.stall_open);
    RB_EXPECT_EQ_UINT(state.money, 12);
    RB_EXPECT(state.customers[0].outcome == SEEDLING_OUTCOME_SERVED);
}

/* Fewer come, the first of a new garden in half the time; whoever does goes without buying. */
RB_TEST(seedling_rules, few_pass_by_a_closed_stall_and_go) {
    seedling_state state = market(1);
    seedling_start(&state, &state.tuning, &state.ground, state.farmer.position, 1);
    state.shelves[SEEDLING_PLANT_CARROT] = 1;
    pass(&state, 14.75f);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 0);
    RB_EXPECT(pass(&state, 3.5f).type == SEEDLING_EVENT_PASSED);
    RB_EXPECT(state.customers[0].outcome == SEEDLING_OUTCOME_CLOSED);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 1);
    RB_EXPECT_EQ_UINT(state.money, 0);
    pass(&state, 26.5f);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 1);
    pass(&state, MARKET_DT);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 2);
}

/* It counts once they have looked: opened or closed while they were on their way. */
RB_TEST(seedling_rules, a_customer_on_the_way_finds_the_stall_as_it_is_by_then) {
    seedling_state state = market(1);
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    pass(&state, 11.0f);
    state.stall_open = false;
    pass(&state, MARKET_DT);
    RB_EXPECT(pass(&state, 2.0f).type == SEEDLING_EVENT_PASSED);
    state = market(1);
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    state.stall_open = false;
    state.customer_time = 20.0f;
    pass(&state, 11.0f);
    RB_EXPECT_EQ_UINT(state.customer_count, 1);
    state.stall_open = true;
    pass(&state, MARKET_DT);
    RB_EXPECT(pass(&state, 2.0f).type == SEEDLING_EVENT_SOLD);
}

/* As they come, not only as they are counted: unlocked and never gathered, nobody wants it. */
RB_TEST(seedling_rules, customers_ask_only_for_what_was_gathered) {
    for (u32 gathered = 0; gathered <= 1; ++gathered) {
        seedling_state         state = market(7);
        seedling_plant_tuning *tulip = &state.tuning.plants[SEEDLING_PLANT_TULIP];
        RB_EXPECT(state.unlocked[SEEDLING_PLANT_TULIP]);
        tulip->wanted = 100;
        tulip->wanted_first = 100;
        tulip->wanted_full_after = 50;
        state.gathered[SEEDLING_PLANT_TULIP] = gathered;
        u32 asked = 0;
        for (u32 i = 0; i < 30; ++i) {
            asked += pass(&state, 10.0f).plant == SEEDLING_PLANT_TULIP ? 1u : 0u;
        }
        RB_EXPECT(gathered == 0 ? asked == 0 : asked > 20);
    }
}

/* The pumpkin, wanted most, is not: it is not unlocked. Three carrots a tulip. */
RB_TEST(seedling_rules, customers_ask_for_the_plants_unlocked_by_how_much_each_is_wanted) {
    seedling_state state = market(7);
    RB_EXPECT(state.unlocked[SEEDLING_PLANT_CARROT] && state.unlocked[SEEDLING_PLANT_TULIP]);
    RB_EXPECT(!state.unlocked[SEEDLING_PLANT_PUMPKIN]);
    state.tuning.plants[SEEDLING_PLANT_CARROT].wanted = 3;
    state.tuning.plants[SEEDLING_PLANT_TULIP].wanted = 1;
    state.tuning.plants[SEEDLING_PLANT_PUMPKIN].wanted = 100;
    u32 asked[SEEDLING_PLANT_COUNT] = {0};
    for (u32 i = 0; i < 400; ++i) {
        ++asked[pass(&state, 10.0f).plant];
    }
    /* The first ten seconds have nobody at the stall. */
    RB_EXPECT_EQ_UINT(asked[SEEDLING_PLANT_CARROT] + asked[SEEDLING_PLANT_TULIP], 399);
    RB_EXPECT(asked[SEEDLING_PLANT_TULIP] > 70 && asked[SEEDLING_PLANT_TULIP] < 130);
    RB_EXPECT_EQ_UINT(asked[SEEDLING_PLANT_PUMPKIN], 0);
}

/* From nobody to all who would, with what was gathered. */
RB_TEST(seedling_rules, a_plant_is_asked_for_more_as_more_is_gathered) {
    seedling_state         state = market(1);
    seedling_plant_tuning *is = &state.tuning.plants[SEEDLING_PLANT_TULIP];
    is->wanted = 35;
    is->wanted_first = 10;
    is->wanted_full_after = 100;
    static const struct {
        u32 gathered;
        u32 wanted;
    } cases[] = {{0, 0}, {1, 10}, {50, 23}, {99, 35}, {100, 35}, {500, 35}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        state.gathered[SEEDLING_PLANT_TULIP] = cases[i].gathered;
        RB_EXPECT_EQ_UINT(seedling_get_wanted(&state, SEEDLING_PLANT_TULIP), cases[i].wanted);
    }
    state.unlocked[SEEDLING_PLANT_TULIP] = false;
    RB_EXPECT_EQ_UINT(seedling_get_wanted(&state, SEEDLING_PLANT_TULIP), 0);
    is->wanted_full_after = 0;
    state.unlocked[SEEDLING_PLANT_TULIP] = true;
    state.gathered[SEEDLING_PLANT_TULIP] = 0;
    RB_EXPECT_EQ_UINT(seedling_get_wanted(&state, SEEDLING_PLANT_TULIP), 35);
}

/* None at all, not even one who goes in the step it came. */
RB_TEST(seedling_rules, nobody_comes_without_a_road_or_a_wish) {
    seedling_state state = market(1);
    state.tuning.plants[SEEDLING_PLANT_CARROT].wanted = 0;
    pass(&state, 30.0f);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 0);
    state = market(1);
    state.ground.road = (seedling_road){0};
    pass(&state, 30.0f);
    RB_EXPECT_EQ_UINT(state.next_customer_id, 0);
}

RB_TEST(seedling_rules, a_plant_given_is_unlocked) {
    seedling_state state = market(1);
    RB_EXPECT(seedling_give(&state, SEEDLING_PLANT_PUMPKIN, 2, 3));
    RB_EXPECT_EQ_UINT(state.seeds[SEEDLING_PLANT_PUMPKIN], 2);
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_PUMPKIN], 3);
    RB_EXPECT_EQ_UINT(state.gathered[SEEDLING_PLANT_PUMPKIN], 3);
    RB_EXPECT(state.unlocked[SEEDLING_PLANT_PUMPKIN]);
}

RB_TEST(seedling_rules, no_more_is_given_than_one_can_have) {
    seedling_state state = market(1);
    RB_EXPECT(!seedling_give(&state, SEEDLING_PLANT_PUMPKIN, 1, SEEDLING_MOST + 1));
    RB_EXPECT_EQ_UINT(state.seeds[SEEDLING_PLANT_PUMPKIN], 0);
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_PUMPKIN], 0);
    RB_EXPECT(!state.unlocked[SEEDLING_PLANT_PUMPKIN]);
    RB_EXPECT(seedling_give(&state, SEEDLING_PLANT_PUMPKIN, 0, SEEDLING_MOST));
    RB_EXPECT(!seedling_give(&state, SEEDLING_PLANT_PUMPKIN, 0, 1));
}

/* A crowd faster than the road empties: the array's end is where it stops. */
RB_TEST(seedling_rules, no_more_customers_come_than_the_road_holds) {
    seedling_state state = market(1);
    state.tuning.stall[0].customer_seconds = MARKET_DT;
    state.tuning.customer_look_seconds = 60.0f;
    pass(&state, 20.0f);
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
    pass(&quiet, 45.0f);
    pass(&busy, 45.0f);
    RB_EXPECT(busy.customer_count > 0);
    for (u32 i = 0; i < ground.width * ground.height; ++i) {
        RB_EXPECT(quiet.ground.cells[i].wild == busy.ground.cells[i].wild);
    }
}
