/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* What the farmer says to itself: when each hint comes, what makes it leave, how often. */
#include "rb_test.h"

#include "seedling_hints.h"

#define DT 0.5f
/* Longer than any hint that leaves by itself. */
#define LONG 40u

typedef struct scene {
    seedling_state state;
    seedling_hints hints;
} scene;

/* A garden of 3x3 cells, all the farmer's, where one was hoed: the keys are known. */
static scene *scene_start(void) {
    static scene           at;
    static seedling_ground ground;
    const seedling_tuning  tuning = {.can_doses = {8, 24, 60},
                                     .watered_seconds = 30.0f,
                                     .thirsty_seconds = 60.0f,
                                     .dying_seconds = 30.0f,
                                     .plants = {[SEEDLING_PLANT_CARROT] = {.grow_seconds = 60.0f}}};
    ground = (seedling_ground){.width = 3, .height = 3, .land = {{0, 0}, 3, 3}};
    for (u32 i = 0; i < 9; ++i) {
        ground.cells[i].place = SEEDLING_PLACE_LAND;
    }
    at.hints = (seedling_hints){0};
    seedling_start(&at.state, &tuning, &ground, (rb_vec2){24.0f, 24.0f}, 1);
    at.state.ground.cells[0].hoed = true;
    return &at;
}

static void step(scene *at) {
    const seedling_events none = {0};
    seedling_hints_update(&at->hints, &at->state, &none, DT);
}

/* A step in which `event` happened. */
static void step_with(scene *at, seedling_event event) {
    const seedling_events events = {.items = {event}, .count = 1};
    seedling_hints_update(&at->hints, &at->state, &events, DT);
}

static void step_refused(scene *at, seedling_refusal refusal) {
    step_with(at, (seedling_event){.type = SEEDLING_EVENT_REFUSED, .refusal = refusal});
}

static void step_long(scene *at) {
    for (u32 i = 0; i < LONG; ++i) {
        step(at);
    }
}

static void plant(scene *at, u32 cell, seedling_condition condition) {
    at->state.ground.cells[cell].hoed = true;
    at->state.ground.cells[cell].plant = SEEDLING_PLANT_CARROT;
    seedling_set_condition(&at->state.tuning, &at->state.ground.cells[cell], condition, 0.1f);
}

RB_TEST(seedling_hints, the_keys_are_there_until_a_cell_is_hoed) {
    scene *at = scene_start();
    at->state.ground.cells[0].hoed = false;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_KEYS);
    step_long(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_KEYS);
    at->state.ground.cells[4].hoed = true;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    RB_EXPECT_EQ_UINT(at->hints.told[SEEDLING_HINT_KEYS], 1);
}

RB_TEST(seedling_hints, one_leaves_when_it_is_done) {
    scene *at = scene_start();
    plant(at, 1, SEEDLING_CONDITION_THIRSTY);
    plant(at, 2, SEEDLING_CONDITION_THIRSTY);
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_THIRSTY);
    /* One watered is enough, and the other does not bring it back. */
    seedling_set_condition(&at->state.tuning, &at->state.ground.cells[1],
                           SEEDLING_CONDITION_GROWING, 0.0f);
    step_with(at, (seedling_event){.type = SEEDLING_EVENT_WATERED});
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    step_long(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    RB_EXPECT_EQ_UINT(at->hints.told[SEEDLING_HINT_THIRSTY], 1);
    /* Dying is something else. */
    seedling_set_condition(&at->state.tuning, &at->state.ground.cells[2], SEEDLING_CONDITION_DYING,
                           0.0f);
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_DYING);
}

RB_TEST(seedling_hints, one_leaves_after_the_time_to_read_it) {
    scene *at = scene_start();
    at->state.harvest[SEEDLING_PLANT_CARROT] = 3;
    step(at);
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_HARVEST);
    step_long(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    RB_EXPECT_EQ_UINT(at->hints.told[SEEDLING_HINT_HARVEST], 1);
}

/* From the harvest to the first coins, as each comes true. */
RB_TEST(seedling_hints, the_first_sale_is_led_to) {
    scene *at = scene_start();
    at->state.harvest[SEEDLING_PLANT_CARROT] = 3;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_HARVEST);
    at->state.harvest[SEEDLING_PLANT_CARROT] = 0;
    at->state.shelves[SEEDLING_PLANT_CARROT] = 3;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_STALL);
    at->state.stall_open = true;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    at->state.money = 4;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_SALE);
}

/* Put on the shelves and opened in one visit: there was nothing to say. */
RB_TEST(seedling_hints, what_is_done_already_is_not_told) {
    scene *at = scene_start();
    at->state.shelves[SEEDLING_PLANT_CARROT] = 3;
    at->state.stall_open = true;
    step_long(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    RB_EXPECT_EQ_UINT(at->hints.told[SEEDLING_HINT_STALL], 0);
}

RB_TEST(seedling_hints, a_refusal_is_explained_twice) {
    static const struct {
        seedling_refusal refusal;
        seedling_hint    hint;
    } REASONS[] = {
        {SEEDLING_REFUSAL_TOOL, SEEDLING_HINT_TOOL},
        {SEEDLING_REFUSAL_WATER, SEEDLING_HINT_WATER},
        {SEEDLING_REFUSAL_SEEDS, SEEDLING_HINT_SEEDS},
        {SEEDLING_REFUSAL_MONEY, SEEDLING_HINT_MONEY},
        {SEEDLING_REFUSAL_FAR_FROM_WATER, SEEDLING_HINT_FAR_FROM_WATER},
    };
    scene *at = scene_start();
    for (u32 i = 0; i < RB_ARRAY_COUNT(REASONS); ++i) {
        for (u32 time = 0; time < 2; ++time) {
            /* Asked again while it is there, it is the same time. */
            step_refused(at, REASONS[i].refusal);
            step_refused(at, REASONS[i].refusal);
            RB_EXPECT(at->hints.shown == REASONS[i].hint);
            step_long(at);
            RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
        }
        step_refused(at, REASONS[i].refusal);
        RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    }
}

/* Bought or found: with it the hint is of no use. */
RB_TEST(seedling_hints, what_was_missing_and_is_there_ends_its_hint) {
    scene *at = scene_start();
    at->state.tuning.lot_price = 100;
    at->state.water = 0;
    at->state.stall_open = true;
    at->hints.told[SEEDLING_HINT_SALE] = 1;
    at->hints.told[SEEDLING_HINT_CHOICE] = 1;
    static const seedling_refusal REASONS[] = {SEEDLING_REFUSAL_TOOL, SEEDLING_REFUSAL_WATER,
                                               SEEDLING_REFUSAL_SEEDS, SEEDLING_REFUSAL_MONEY};
    u32 *const missing[] = {&at->state.tools[SEEDLING_TOOL_AXE], &at->state.water,
                            &at->state.seeds[SEEDLING_PLANT_TULIP], &at->state.money};
    for (u32 i = 0; i < RB_ARRAY_COUNT(REASONS); ++i) {
        step_refused(at, REASONS[i]);
        step(at);
        RB_EXPECT(at->hints.shown != SEEDLING_HINT_NONE);
        if (REASONS[i] == SEEDLING_REFUSAL_MONEY) {
            at->state.money = 99; /* still too dear */
            step(at);
            RB_EXPECT(at->hints.shown == SEEDLING_HINT_MONEY);
        }
        *missing[i] += 1;
        step(at);
        RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    }
    /* A sprinkler built elsewhere brings no water; a well does. */
    step_refused(at, SEEDLING_REFUSAL_FAR_FROM_WATER);
    step_with(at, (seedling_event){.type = SEEDLING_EVENT_BUILT,
                                   .building = SEEDLING_BUILDING_SPRINKLER});
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_FAR_FROM_WATER);
    step_with(at,
              (seedling_event){.type = SEEDLING_EVENT_BUILT, .building = SEEDLING_BUILDING_WELL});
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
}

RB_TEST(seedling_hints, a_refusal_that_says_it_all_has_none) {
    scene *at = scene_start();
    step_refused(at, SEEDLING_REFUSAL_FULL_CAN);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    step_refused(at, SEEDLING_REFUSAL_WATERED);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    step_refused(at, SEEDLING_REFUSAL_LAND);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
}

/* It answers what was just asked; what was there before is told again after it. */
RB_TEST(seedling_hints, a_refusal_comes_first) {
    scene *at = scene_start();
    at->state.harvest[SEEDLING_PLANT_CARROT] = 3;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_HARVEST);
    step_refused(at, SEEDLING_REFUSAL_SEEDS);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_SEEDS);
    RB_EXPECT_EQ_UINT(at->hints.told[SEEDLING_HINT_HARVEST], 0);
    /* Asked for again and again, it still leaves its place once it was read. */
    for (u32 i = 0; i < 8; ++i) {
        step_refused(at, SEEDLING_REFUSAL_SEEDS);
    }
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_HARVEST);
    RB_EXPECT_EQ_UINT(at->hints.told[SEEDLING_HINT_SEEDS], 1);
}

/* Over what is there, whether new or refused, and nothing refused covers it. */
RB_TEST(seedling_hints, a_plant_that_dies_does_not_wait) {
    scene *at = scene_start();
    at->state.harvest[SEEDLING_PLANT_CARROT] = 3;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_HARVEST);
    plant(at, 1, SEEDLING_CONDITION_DYING);
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_DYING);
    step_refused(at, SEEDLING_REFUSAL_TOOL);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_DYING);
    RB_EXPECT_EQ_UINT(at->hints.told[SEEDLING_HINT_TOOL], 0);
    seedling_set_condition(&at->state.tuning, &at->state.ground.cells[1],
                           SEEDLING_CONDITION_GROWING, 0.0f);
    step_with(at, (seedling_event){.type = SEEDLING_EVENT_WATERED});
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_HARVEST);
}

RB_TEST(seedling_hints, how_to_choose_comes_with_a_second_kind_of_seeds) {
    scene *at = scene_start();
    at->state.seeds[SEEDLING_PLANT_CARROT] = 5;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_NONE);
    at->state.seeds[SEEDLING_PLANT_TULIP] = 1;
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_CHOICE);
}

/* Without water nothing can be done for the plant. */
RB_TEST(seedling_hints, the_empty_can_comes_before_a_plant_that_dies) {
    scene *at = scene_start();
    at->state.water = 0;
    plant(at, 1, SEEDLING_CONDITION_DYING);
    step(at);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_DYING);
    step_refused(at, SEEDLING_REFUSAL_WATER);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_WATER);
    RB_EXPECT_EQ_UINT(at->hints.told[SEEDLING_HINT_DYING], 0);
    /* The can filled, the plant is still there to water. */
    at->state.water = 8;
    step(at);
    RB_EXPECT_EQ_UINT(at->hints.told[SEEDLING_HINT_WATER], 1);
    RB_EXPECT(at->hints.shown == SEEDLING_HINT_DYING);
}

/* Their names are keys of the save: two alike would be one. */
RB_TEST(seedling_hints, each_has_a_name_of_its_own) {
    for (u32 i = 0; i < SEEDLING_HINT_COUNT; ++i) {
        for (u32 j = 0; j < i; ++j) {
            RB_EXPECT(!rb_string_equals(seedling_hint_name((seedling_hint)i),
                                        seedling_hint_name((seedling_hint)j)));
        }
    }
}
