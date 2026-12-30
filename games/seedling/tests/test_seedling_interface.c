/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* What Seedling's interface shows of what the farmer has. No window. */
#include "rb_test.h"

#include "seedling_interface.h"

/* With many plants to grow, those there is nothing of would only be in the way. */
RB_TEST(seedling_interface, the_goods_are_only_what_there_is) {
    seedling_state state = {0};
    seedling_input input = {0};
    seedling_good  goods[SEEDLING_MAX_GOODS];
    state.unlocked[SEEDLING_PLANT_CARROT] = true;
    RB_EXPECT_EQ_UINT(seedling_interface_get_goods(&state, &input, goods), 0);
    state.harvest[SEEDLING_PLANT_CARROT] = 4;
    state.seeds[SEEDLING_PLANT_CARROT] = 6;
    state.seeds[SEEDLING_PLANT_PUMPKIN] = 2;
    state.buildings[SEEDLING_BUILDING_WELL] = 1;
    /* The seeds first, then what can be built, then the harvest. */
    RB_REQUIRE(seedling_interface_get_goods(&state, &input, goods) == 4);
    RB_EXPECT_EQ_UINT(goods[0].picture.cell, SEEDLING_TILE_CARROT_SEEDS);
    RB_EXPECT_EQ_UINT(goods[0].count, 6);
    RB_EXPECT_EQ_UINT(goods[1].picture.cell, SEEDLING_TILE_PUMPKIN_SEEDS);
    RB_EXPECT_EQ_UINT(goods[1].count, 2);
    RB_EXPECT_EQ_UINT(goods[2].picture.cell, SEEDLING_TILE_WELL);
    RB_EXPECT_EQ_UINT(goods[2].count, 1);
    RB_EXPECT_EQ_UINT(goods[3].picture.cell, SEEDLING_TILE_CARROT_RIPE);
    RB_EXPECT_EQ_UINT(goods[3].count, 4);
    RB_EXPECT(goods[0].kind == SEEDLING_GOOD_SEEDS && goods[1].kind == SEEDLING_GOOD_SEEDS);
    RB_EXPECT(goods[2].kind == SEEDLING_GOOD_BUILDING && goods[3].kind == SEEDLING_GOOD_HARVEST);
}

RB_TEST(seedling_interface, the_seeds_chosen_stay_when_they_run_out) {
    seedling_state state = {0};
    seedling_input input = {
        .choice = {.type = SEEDLING_ACTION_PLANT, .plant = SEEDLING_PLANT_TULIP}};
    seedling_good goods[SEEDLING_MAX_GOODS];
    state.seeds[SEEDLING_PLANT_CARROT] = 1;
    RB_REQUIRE(seedling_interface_get_goods(&state, &input, goods) == 2);
    RB_EXPECT(!goods[0].chosen && goods[1].chosen);
    RB_EXPECT_EQ_UINT(goods[1].picture.cell, SEEDLING_TILE_TULIP_SEEDS);
    RB_EXPECT_EQ_UINT(goods[1].count, 0);
}
