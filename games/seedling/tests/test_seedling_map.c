/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The game's own map as the rules get it: the land, the lots for sale, the water. No window. */
#include "rb_test.h"

#include "assets_fixture.h"
#include "seedling_map.h"

/* Every cell of a lot of 16x12, from its top left. */
static bool lot_is(const seedling_ground *ground, i32 left, i32 top, bool closed) {
    for (i32 y = top; y < top + 12; ++y) {
        for (i32 x = left; x < left + 16; ++x) {
            const seedling_cell *cell = seedling_get_cell(ground, (seedling_spot){x, y});
            if (cell == NULL || cell->closed != closed ||
                (cell->place != SEEDLING_PLACE_LAND && cell->place != SEEDLING_PLACE_WELL)) {
                return false;
            }
        }
    }
    return true;
}

RB_TEST(seedling_map, the_games_map_has_its_land_its_lots_and_its_water) {
    static seedling_ground ground; /* too large for the stack */
    rb_test_assets         test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    seedling_map map;
    bool         loaded = seedling_map_load(&map, test.assets, test.window.renderer, &ground);
    RB_EXPECT(loaded);
    if (loaded) {
        /* The farmer's, then the lots at its left, at its right and below. */
        RB_EXPECT(lot_is(&ground, 24, 16, false));
        RB_EXPECT(lot_is(&ground, 8, 16, true));
        RB_EXPECT(lot_is(&ground, 40, 16, true));
        RB_EXPECT(lot_is(&ground, 24, 28, true));

        u32 wells = 0;
        u32 closed_wells = 0;
        for (u32 i = 0; i < ground.width * ground.height; ++i) {
            const seedling_cell *cell = &ground.cells[i];
            if (cell->place == SEEDLING_PLACE_WELL) {
                RB_EXPECT(cell->solid);
                wells += cell->closed ? 0u : 1u;
                closed_wells += cell->closed ? 1u : 0u;
            }
        }
        /* The well, and the pond of the lot below. */
        RB_EXPECT_EQ_UINT(wells, 1);
        RB_EXPECT_EQ_UINT(closed_wells, 24);
        seedling_map_unload(&map);
    }
    rb_test_assets_close(&test);
}
