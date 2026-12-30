/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's orders: the shelves filled and emptied, the stall opened, what the money buys. */
#include "rb_test.h"

#include "seedling_trade.h"

/* The tests' own, so that tuning the game does not change what they expect. */
static const seedling_tuning TUNING = {
    .walk_speed = 72.0f,
    .can_doses = {3, 9, 20},
    .stall = {{.shelf_room = 5}, {.shelf_room = 8, .price = 500}, {.shelf_room = 12, .price = 900}},
    .building_price = {[SEEDLING_BUILDING_SPRINKLER] = 400, [SEEDLING_BUILDING_WELL] = 1000},
    .tool_price = {[SEEDLING_TOOL_CAN] = {0, 300, 1500},
                   [SEEDLING_TOOL_AXE] = {600, 2500},
                   [SEEDLING_TOOL_SCYTHE] = {800}},
    .plants = {[SEEDLING_PLANT_CARROT] = {.seed_price = 5},
               [SEEDLING_PLANT_TULIP] = {.seed_price = 20, .unlock_price = 150},
               [SEEDLING_PLANT_PUMPKIN] = {.seed_price = 100, .unlock_price = 1200}},
};

static const seedling_order FILL = {.type = SEEDLING_ORDER_FILL};
static const seedling_order OPEN = {.type = SEEDLING_ORDER_OPEN};
static const seedling_order CLOSE = {.type = SEEDLING_ORDER_CLOSE};
static const seedling_order ENLARGE = {.type = SEEDLING_ORDER_ENLARGE};

static seedling_state trader(u32 money) {
    seedling_ground ground = {.width = 1, .height = 1};
    seedling_state  state;
    seedling_start(&state, &TUNING, &ground, (rb_vec2){8.0f, 8.0f}, 1);
    state.money = money;
    return state;
}

static seedling_order on(seedling_order_type type, seedling_plant plant, u32 count) {
    return (seedling_order){.type = type, .plant = plant, .count = count};
}

static seedling_order tool(seedling_tool which) {
    return (seedling_order){.type = SEEDLING_ORDER_TOOL, .tool = which};
}

/* Whether it is refused, and changes neither the money nor the shelves. */
static bool refused(seedling_state *state, seedling_order order) {
    u32 money = state->money;
    u32 shelved = seedling_count_shelved(state);
    return !seedling_can_order(state, order) && !seedling_run_order(state, order) &&
           state->money == money && seedling_count_shelved(state) == shelved;
}

/* As many as one wants, at the same price: carried, not built. */
RB_TEST(seedling_trade, sprinklers_and_wells_are_bought_one_at_a_time) {
    seedling_state state = trader(1500);
    seedling_order sprinkler = {.type = SEEDLING_ORDER_BUILDING,
                                .building = SEEDLING_BUILDING_SPRINKLER};
    seedling_order well = {.type = SEEDLING_ORDER_BUILDING, .building = SEEDLING_BUILDING_WELL};
    RB_EXPECT(seedling_run_order(&state, sprinkler) && seedling_run_order(&state, well));
    RB_EXPECT_EQ_UINT(state.money, 100);
    RB_EXPECT_EQ_UINT(state.buildings[SEEDLING_BUILDING_SPRINKLER], 1);
    RB_EXPECT_EQ_UINT(state.buildings[SEEDLING_BUILDING_WELL], 1);
    RB_EXPECT_EQ_UINT(seedling_order_price(&state, sprinkler), 400);
    RB_EXPECT(refused(&state, sprinkler));
    state.money = 9000;
    state.buildings[SEEDLING_BUILDING_WELL] = SEEDLING_MOST;
    RB_EXPECT(refused(&state, well));
    RB_EXPECT(refused(&state, (seedling_order){.type = SEEDLING_ORDER_BUILDING}));
}

/* ============================================================================
 * The stall
 * ========================================================================== */

RB_TEST(seedling_trade, the_harvest_goes_on_the_shelves_and_back) {
    seedling_state state = trader(0);
    seedling_order put = on(SEEDLING_ORDER_PUT, SEEDLING_PLANT_CARROT, 1);
    seedling_order take = on(SEEDLING_ORDER_TAKE, SEEDLING_PLANT_CARROT, 1);
    RB_EXPECT(refused(&state, put) && refused(&state, take));
    state.harvest[SEEDLING_PLANT_CARROT] = 2;
    RB_EXPECT(seedling_run_order(&state, put));
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_CARROT], 1);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 1);
    RB_EXPECT(refused(&state, on(SEEDLING_ORDER_PUT, SEEDLING_PLANT_CARROT, 2)));
    RB_EXPECT(refused(&state, on(SEEDLING_ORDER_PUT, SEEDLING_PLANT_TULIP, 1)));
    RB_EXPECT(refused(&state, on(SEEDLING_ORDER_PUT, SEEDLING_PLANT_NONE, 1)));
    RB_EXPECT(seedling_run_order(&state, take));
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_CARROT], 2);
    RB_EXPECT_EQ_UINT(seedling_count_shelved(&state), 0);
    /* No more is taken back than one can have. */
    state.shelves[SEEDLING_PLANT_CARROT] = 1;
    state.harvest[SEEDLING_PLANT_CARROT] = SEEDLING_MOST;
    RB_EXPECT(refused(&state, take));
}

RB_TEST(seedling_trade, the_shelves_are_filled_with_a_piece_of_each_in_turn) {
    seedling_state state = trader(0);
    RB_EXPECT(refused(&state, FILL));
    state.harvest[SEEDLING_PLANT_CARROT] = 9;
    state.harvest[SEEDLING_PLANT_PUMPKIN] = 2;
    RB_EXPECT(seedling_run_order(&state, FILL));
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 3);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_PUMPKIN], 2);
    RB_EXPECT_EQ_UINT(state.harvest[SEEDLING_PLANT_CARROT], 6);
    /* Full. */
    RB_EXPECT(refused(&state, FILL));
    RB_EXPECT(refused(&state, on(SEEDLING_ORDER_PUT, SEEDLING_PLANT_CARROT, 1)));
    /* With fewer places than what is there already, as after a change of the numbers. */
    state.tuning.stall[0].shelf_room = 2;
    RB_EXPECT(refused(&state, FILL));
}

RB_TEST(seedling_trade, the_stall_opens_with_something_to_sell) {
    seedling_state state = trader(0);
    RB_EXPECT(refused(&state, OPEN) && refused(&state, CLOSE));
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    RB_EXPECT(seedling_run_order(&state, OPEN) && state.stall_open);
    RB_EXPECT(refused(&state, OPEN));
    RB_EXPECT(seedling_run_order(&state, CLOSE) && !state.stall_open);
    RB_EXPECT_EQ_UINT(state.shelves[SEEDLING_PLANT_CARROT], 2);
}

/* An open stall with nothing on it would send every customer away. */
RB_TEST(seedling_trade, the_stall_closes_when_its_last_piece_is_taken_back) {
    seedling_state state = trader(0);
    state.shelves[SEEDLING_PLANT_CARROT] = 2;
    state.stall_open = true;
    seedling_order take = on(SEEDLING_ORDER_TAKE, SEEDLING_PLANT_CARROT, 1);
    RB_EXPECT(seedling_run_order(&state, take) && state.stall_open);
    RB_EXPECT(seedling_run_order(&state, take) && !state.stall_open);
}

/* ============================================================================
 * The shop
 * ========================================================================== */

RB_TEST(seedling_trade, seeds_are_bought_by_the_packet) {
    seedling_state state = trader(27);
    RB_EXPECT_EQ_UINT(
        seedling_order_price(&state, on(SEEDLING_ORDER_SEEDS, SEEDLING_PLANT_CARROT, 5)), 25);
    RB_EXPECT(seedling_run_order(&state, on(SEEDLING_ORDER_SEEDS, SEEDLING_PLANT_CARROT, 5)));
    RB_EXPECT_EQ_UINT(state.seeds[SEEDLING_PLANT_CARROT], 5);
    RB_EXPECT_EQ_UINT(state.money, 2);
    RB_EXPECT(refused(&state, on(SEEDLING_ORDER_SEEDS, SEEDLING_PLANT_CARROT, 1)));
    state.money = 100;
    RB_EXPECT(refused(&state, on(SEEDLING_ORDER_SEEDS, SEEDLING_PLANT_CARROT, 0)));
    state.seeds[SEEDLING_PLANT_CARROT] = SEEDLING_MOST;
    RB_EXPECT(refused(&state, on(SEEDLING_ORDER_SEEDS, SEEDLING_PLANT_CARROT, 1)));
}

/* As many as would make a price that starts again from 0. */
RB_TEST(seedling_trade, no_count_makes_seeds_cheap) {
    seedling_state state = trader(SEEDLING_MOST);
    state.tuning.plants[SEEDLING_PLANT_CARROT].seed_price = 100000;
    seedling_order many = on(SEEDLING_ORDER_SEEDS, SEEDLING_PLANT_CARROT, 42950);
    RB_EXPECT_EQ_UINT(seedling_order_price(&state, many), UINT32_MAX);
    RB_EXPECT(refused(&state, many));
}

RB_TEST(seedling_trade, a_plant_is_unlocked_once_then_its_seeds_are_for_sale) {
    seedling_state state = trader(200);
    seedling_order unlock = on(SEEDLING_ORDER_UNLOCK, SEEDLING_PLANT_TULIP, 0);
    seedling_order seeds = on(SEEDLING_ORDER_SEEDS, SEEDLING_PLANT_TULIP, 1);
    RB_EXPECT(!seedling_is_for_sale(&state, seeds) && refused(&state, seeds));
    RB_EXPECT_EQ_UINT(seedling_order_price(&state, unlock), 150);
    RB_EXPECT(seedling_run_order(&state, unlock));
    RB_EXPECT_EQ_UINT(state.money, 50);
    RB_EXPECT(state.unlocked[SEEDLING_PLANT_TULIP]);
    RB_EXPECT(!seedling_is_for_sale(&state, unlock) && refused(&state, unlock));
    RB_EXPECT(seedling_run_order(&state, seeds));
    RB_EXPECT_EQ_UINT(state.money, 30);
    /* The carrot has no price for it: there from the start. */
    RB_EXPECT(!seedling_is_for_sale(&state, on(SEEDLING_ORDER_UNLOCK, SEEDLING_PLANT_CARROT, 0)));
}

RB_TEST(seedling_trade, the_stall_is_enlarged_twice) {
    seedling_state state = trader(1400);
    RB_EXPECT_EQ_UINT(seedling_order_price(&state, ENLARGE), 500);
    RB_EXPECT(seedling_run_order(&state, ENLARGE));
    RB_EXPECT_EQ_UINT(seedling_shelf_room(&state), 8);
    RB_EXPECT_EQ_UINT(seedling_order_price(&state, ENLARGE), 900);
    RB_EXPECT(seedling_run_order(&state, ENLARGE));
    RB_EXPECT_EQ_UINT(state.money, 0);
    RB_EXPECT_EQ_UINT(seedling_shelf_room(&state), 12);
    RB_EXPECT(!seedling_is_for_sale(&state, ENLARGE));
    RB_EXPECT_EQ_UINT(seedling_order_price(&state, ENLARGE), 0);
    RB_EXPECT(refused(&state, ENLARGE));
}

RB_TEST(seedling_trade, each_tool_is_bought_level_by_level) {
    seedling_state state = trader(3100);
    RB_EXPECT_EQ_UINT(seedling_order_price(&state, tool(SEEDLING_TOOL_AXE)), 600);
    RB_EXPECT(seedling_run_order(&state, tool(SEEDLING_TOOL_AXE)));
    RB_EXPECT_EQ_UINT(state.tools[SEEDLING_TOOL_AXE], 1);
    RB_EXPECT(seedling_run_order(&state, tool(SEEDLING_TOOL_AXE)));
    RB_EXPECT_EQ_UINT(state.money, 0);
    RB_EXPECT(!seedling_is_for_sale(&state, tool(SEEDLING_TOOL_AXE)));
    /* The first can is the farmer's already. */
    RB_EXPECT_EQ_UINT(seedling_order_price(&state, tool(SEEDLING_TOOL_CAN)), 300);
    RB_EXPECT(refused(&state, tool(SEEDLING_TOOL_CAN)));
    state.money = 300;
    RB_EXPECT(seedling_run_order(&state, tool(SEEDLING_TOOL_CAN)));
    RB_EXPECT_EQ_UINT(seedling_can_room(&state), 9);
    RB_EXPECT_EQ_UINT(state.water, 3); /* a larger can, no more water */
    RB_EXPECT(!seedling_is_for_sale(&state, tool(SEEDLING_TOOL_HANDS)));
}
