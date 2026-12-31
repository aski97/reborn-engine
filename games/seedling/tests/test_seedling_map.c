/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The game's own map as the rules get it: the land, the lots, the water, the road. */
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

/* One a cell, and never where something stays once it is cleared. */
RB_TEST(seedling_map, an_obstacle_needs_a_free_cell) {
    static seedling_ground ground; /* too large for the stack */
    ground = (seedling_ground){.width = 3, .height = 2};
    ground.cells[4].solid = true;
    const seedling_spot free_spot = {2, 1};
    RB_EXPECT(!seedling_map_put_obstacle(&ground, (seedling_spot){1, 1}, SEEDLING_OBSTACLE_TREE));
    RB_EXPECT(ground.cells[4].obstacle == SEEDLING_OBSTACLE_NONE);
    RB_EXPECT(seedling_map_put_obstacle(&ground, free_spot, SEEDLING_OBSTACLE_WEEDS));
    RB_EXPECT(!seedling_map_put_obstacle(&ground, free_spot, SEEDLING_OBSTACLE_TREE));
    RB_EXPECT(ground.cells[5].obstacle == SEEDLING_OBSTACLE_WEEDS);
}

/* Marks what a farmer without tools can walk to from `spot`, cells joined by a side. */
static void reach(const seedling_ground *ground, seedling_spot spot, bool *reached) {
    static const seedling_spot WAYS[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    static u32                 queue[SEEDLING_MAX_CELLS];
    u32                        count = 0;
    queue[count++] = (u32)spot.y * ground->width + (u32)spot.x;
    reached[queue[0]] = true;
    for (u32 i = 0; i < count; ++i) {
        for (u32 way = 0; way < RB_ARRAY_COUNT(WAYS); ++way) {
            seedling_spot next = {(i32)(queue[i] % ground->width) + WAYS[way].x,
                                  (i32)(queue[i] / ground->width) + WAYS[way].y};
            u32           index = (u32)next.y * ground->width + (u32)next.x;
            if (!seedling_is_solid(ground, next) && !reached[index]) {
                reached[index] = true;
                queue[count++] = index;
            }
        }
    }
}

/* The land in whole cells, inside the garden; then lots as large, whole lots away from it. */
RB_TEST(seedling_map, lots_are_on_the_grid_of_the_land) {
    static seedling_ground ground; /* too large for the stack */
    const struct {
        rb_rect rect;
        bool    good;
    } lands[] = {{{64, 48, 64, 32}, true},
                 {{64, 48, 0, 0}, false},
                 {{60, 48, 64, 32}, false},
                 {{64, 48, 60, 32}, false}},
      lots[] = {{{0, 48, 64, 32}, true},    {{128, 48, 64, 32}, true}, {{64, 16, 64, 32}, true},
                {{0, 80, 64, 32}, true},    {{16, 48, 64, 32}, false}, {{64, 64, 64, 32}, false},
                {{128, 48, 32, 32}, false}, {{128, 48, 64, 48}, false}};
    for (u32 i = RB_ARRAY_COUNT(lands); i-- > 0;) { /* the good one last, for the lots */
        ground = (seedling_ground){.width = 12, .height = 10};
        const rb_tilemap_object land = {.name = RB_STRING("land"), .rect = lands[i].rect};
        RB_EXPECT(seedling_map_put_land(&ground, &land) == lands[i].good);
    }
    RB_EXPECT_EQ_INT(ground.land.first.x, 4);
    RB_EXPECT_EQ_INT(ground.land.first.y, 3);
    RB_EXPECT(ground.land.width == 4 && ground.land.height == 2);
    for (u32 i = 0; i < RB_ARRAY_COUNT(lots); ++i) {
        const rb_tilemap_object lot = {.name = RB_STRING("lot"), .rect = lots[i].rect};
        RB_EXPECT(seedling_map_check_lot(&ground, &lot) == lots[i].good);
    }
}

/* A garden of 10x4 cells, the stall's last cell in the middle of the road or not. */
RB_TEST(seedling_map, a_road_passes_by_the_stall_inside_the_garden) {
    static seedling_ground  ground; /* too large for the stack */
    const rb_tilemap_object stall = {.name = RB_STRING("stall"), .rect = {48, 16, 48, 16}};
    const struct {
        rb_rect road;
        bool    good;
    } cases[] = {
        {{0, 32, 160, 32}, true},    {{0, 32, 176, 32}, false}, /* out at the right */
        {{-16, 32, 160, 32}, false}, {{0, 48, 160, 32}, false}, /* and below */
        {{0, 32, 0, 0}, false},                                 /* a point */
        {{0, 32, 88, 32}, false},                               /* it ends where they stop */
        {{88, 32, 72, 32}, false},                              /* it begins there */
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        ground = (seedling_ground){.width = 10, .height = 4};
        const rb_tilemap_object road = {.name = RB_STRING("road"), .rect = cases[i].road};
        RB_EXPECT(seedling_map_put_road(&ground, &road, &stall) == cases[i].good);
        if (cases[i].good) {
            RB_EXPECT_NEAR(ground.road.y, 48.0f, 0.0f);
            RB_EXPECT_NEAR(ground.road.stall_x, 88.0f, 0.0f);
        }
    }
}

/* Nobody is stuck without tools: clean soil and the well are reached from the start. */
RB_TEST(seedling_map, a_farmer_without_tools_has_soil_and_water) {
    static seedling_ground ground; /* too large for the stack */
    static bool            reached[SEEDLING_MAX_CELLS];
    rb_test_assets         test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    seedling_map map;
    bool         loaded = seedling_map_load(&map, test.assets, test.window.renderer, &ground);
    RB_EXPECT(loaded);
    if (loaded) {
        reach(
            &ground,
            (seedling_spot){(i32)(map.start.x / SEEDLING_CELL), (i32)(map.start.y / SEEDLING_CELL)},
            reached);
        u32 soil = 0;
        u32 wells = 0;
        u32 kinds[SEEDLING_OBSTACLE_COUNT] = {0};
        for (u32 i = 0; i < ground.width * ground.height; ++i) {
            const seedling_cell *cell = &ground.cells[i];
            soil += reached[i] && cell->place == SEEDLING_PLACE_LAND &&
                            cell->obstacle == SEEDLING_OBSTACLE_NONE
                        ? 1u
                        : 0u;
            /* From the cell below it, on the path. */
            wells += cell->place == SEEDLING_PLACE_WELL && reached[i + ground.width] ? 1u : 0u;
            ++kinds[cell->obstacle];
        }
        RB_EXPECT(soil >= 24);
        RB_EXPECT_EQ_UINT(wells, 1);
        for (u32 kind = 0; kind < SEEDLING_OBSTACLE_COUNT; ++kind) {
            RB_EXPECT(kinds[kind] > 0);
        }
        seedling_map_unload(&map);
    }
    rb_test_assets_close(&test);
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
        /* What stands is told by its picture's name; outside there is nothing. */
        RB_EXPECT(seedling_map_get_prop(&map, (seedling_spot){27, 13}) == SEEDLING_PROP_WELL);
        RB_EXPECT(seedling_map_get_prop(&map, (seedling_spot){32, 13}) == SEEDLING_PROP_STALL);
        RB_EXPECT(seedling_map_get_prop(&map, (seedling_spot){38, 13}) == SEEDLING_PROP_SHOP);
        RB_EXPECT(seedling_map_get_prop(&map, (seedling_spot){27, 14}) == SEEDLING_PROP_COUNT);
        RB_EXPECT(seedling_map_get_prop(&map, (seedling_spot){-1, 0}) == SEEDLING_PROP_COUNT);
        /* The wood, and a pine alone in the meadow, are not to chop; the stall is no tree. */
        const seedling_cell *wood = seedling_get_cell(&ground, (seedling_spot){2, 20});
        const seedling_cell *pine = seedling_get_cell(&ground, (seedling_spot){11, 7});
        const seedling_cell *stall = seedling_get_cell(&ground, (seedling_spot){32, 13});
        RB_EXPECT(wood->place == SEEDLING_PLACE_WOOD && pine->place == SEEDLING_PLACE_WOOD);
        RB_EXPECT(stall->place == SEEDLING_PLACE_STALL);
        /* Wild seeds appear in the meadow, but where that pine's picture would hide them. */
        u32 meadow = 0;
        for (i32 i = 0; i < (i32)(ground.width * ground.height); ++i) {
            const seedling_spot spot = {i % (i32)ground.width, i / (i32)ground.width};
            const seedling_spot below = {spot.x, spot.y + 1};
            if (seedling_get_cell(&ground, spot)->place == SEEDLING_PLACE_MEADOW) {
                RB_EXPECT(seedling_map_get_prop(&map, below) == SEEDLING_PROP_COUNT);
                ++meadow;
            }
        }
        RB_EXPECT(meadow > 0);
        RB_EXPECT(seedling_get_cell(&ground, (seedling_spot){11, 6})->place == SEEDLING_PLACE_NONE);
        /* As wide as its counter and its door, all of it from the path. */
        for (i32 x = 37; x <= 39; ++x) {
            const seedling_cell *shop = seedling_get_cell(&ground, (seedling_spot){x, 13});
            RB_EXPECT(shop->place == SEEDLING_PLACE_SHOP && shop->solid);
            RB_EXPECT(!seedling_is_solid(&ground, (seedling_spot){x, 14}));
        }
        RB_EXPECT(ground.land.first.x == 24 && ground.land.first.y == 16);
        RB_EXPECT(ground.land.width == 16 && ground.land.height == 12);
        /* The customers' road: the middle of the path, from one wood to the other. */
        RB_EXPECT_NEAR(ground.road.y, 15.0f * SEEDLING_CELL, 0.0f);
        RB_EXPECT_NEAR(ground.road.from_x, 8.0f * SEEDLING_CELL, 0.0f);
        RB_EXPECT_NEAR(ground.road.stall_x, 33.5f * SEEDLING_CELL, 0.0f);
        RB_EXPECT_NEAR(ground.road.to_x, 56.0f * SEEDLING_CELL, 0.0f);
        /* The ground has the sign of none. */
        RB_EXPECT(seedling_map_check_props(map.tiles, map.props));
        RB_EXPECT(!seedling_map_check_props(map.tiles, map.ground));
        /* The well, and the pond of the lot below. */
        RB_EXPECT_EQ_UINT(wells, 1);
        RB_EXPECT_EQ_UINT(closed_wells, 24);
        seedling_map_unload(&map);
    }
    rb_test_assets_close(&test);
}
