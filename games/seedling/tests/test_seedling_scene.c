/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The opening scene played whole, with no window: what is told, who moves, how it ends. */
#include <math.h>

#include "rb_test.h"

#include "seedling_scene.h"

#define DT (1.0f / 60.0f)
/* World units of the road in the window: 1280x720. */
#define SEEN 320.0f

/* 64x48 cells with a road, as the game's map. */
static const seedling_state *garden(void) {
    static seedling_state  state;
    static seedling_ground ground;
    const seedling_tuning  tuning = {.customer_speed = 40.0f, .can_doses = {8, 24, 60}};
    ground = (seedling_ground){.width = 64,
                               .height = 48,
                               .land = {{24, 16}, 16, 12},
                               .road = {240.0f, 128.0f, 536.0f, 896.0f}};
    seedling_start(&state, &tuning, &ground, (rb_vec2){520.0f, 240.0f}, 1);
    return &state;
}

/* Long enough to be read, short enough to be watched; each line in its turn, and time for it. */
RB_TEST(seedling_scene, it_tells_its_lines_in_their_order) {
    seedling_scene scene;
    f32            seconds[SEEDLING_LINE_COUNT] = {0};
    u32            last = 0;
    f32            time = 0.0f;
    seedling_scene_start(&scene, garden(), SEEN);
    do {
        RB_REQUIRE((u32)scene.line < SEEDLING_LINE_COUNT);
        RB_EXPECT((u32)scene.line == last || (u32)scene.line == last + 1);
        last = (u32)scene.line;
        seconds[last] += DT;
        time += DT;
    } while (seedling_scene_update(&scene, DT) && time < 60.0f);
    RB_EXPECT(time > 14.0f && time < 20.0f);
    RB_EXPECT_EQ_UINT(last, SEEDLING_LINE_START);
    for (u32 i = 0; i < SEEDLING_LINE_COUNT; ++i) {
        RB_EXPECT(seconds[i] >= 3.5f);
    }
    RB_EXPECT(!seedling_scene_update(&scene, DT)); /* it stays over */
}

/* The garden goes on from there: nobody jumps, and the stall is the one of the rules. */
RB_TEST(seedling_scene, it_ends_as_the_garden_begins) {
    const seedling_state *state = garden();
    seedling_scene        scene;
    seedling_scene_start(&scene, state, SEEN);
    RB_EXPECT_NEAR(scene.stall_age, 1.0f, 0.0f);
    while (seedling_scene_update(&scene, DT)) {
    }
    seedling_people people = seedling_scene_people(&scene);
    RB_EXPECT_NEAR(people.farmer.position.x, state->farmer.position.x, 0.0f);
    RB_EXPECT_NEAR(people.farmer.position.y, state->farmer.position.y, 0.0f);
    RB_EXPECT(people.farmer.facing == state->farmer.facing);
    RB_EXPECT_NEAR(people.farmer.walk_time, 0.0f, 0.0f);
    RB_EXPECT(!people.swing.working);
    RB_EXPECT_NEAR(scene.stall_age, 0.0f, 0.0f);
    RB_EXPECT_NEAR(seedling_scene_darkness(&scene), 0.0f, 0.0f);
}

RB_TEST(seedling_scene, nobody_jumps) {
    seedling_scene scene;
    seedling_scene_start(&scene, garden(), SEEN);
    seedling_people last = seedling_scene_people(&scene);
    f32             age = scene.stall_age;
    RB_EXPECT_NEAR(seedling_scene_darkness(&scene), 1.0f, 0.0f);
    while (seedling_scene_update(&scene, DT)) {
        seedling_people now = seedling_scene_people(&scene);
        rb_vec2         way = rb_vec2_sub(now.farmer.position, last.farmer.position);
        RB_EXPECT(hypotf(way.x, way.y) < 70.0f * DT);
        RB_EXPECT(fabsf(now.customers[0].x - last.customers[0].x) < 70.0f * DT);
        RB_EXPECT(scene.stall_age <= age); /* its colors only come back */
        last = now;
        age = scene.stall_age;
    }
}

/* The elder stops and looks at the stall; the farmer is bent over the weeds until they are gone. */
RB_TEST(seedling_scene, the_elder_looks_and_the_farmer_works) {
    const seedling_state *state = garden();
    seedling_scene        scene;
    u32                   looked = 0;
    u32                   worked = 0;
    seedling_scene_start(&scene, state, SEEN);
    while (seedling_scene_update(&scene, DT)) {
        seedling_people          people = seedling_scene_people(&scene);
        const seedling_customer *elder = &people.customers[0];
        RB_EXPECT_EQ_UINT(seedling_view_customer_pose(elder).cell / SEEDLING_CUSTOMER_COLUMNS, 0);
        if (elder->phase == SEEDLING_CUSTOMER_PHASE_LOOKING) {
            RB_EXPECT_NEAR(elder->x, state->ground.road.stall_x, 1e-3f);
            RB_EXPECT_EQ_UINT(seedling_view_customer_pose(elder).cell,
                              SEEDLING_CUSTOMER_CELL_ELDER_BACK);
            ++looked;
        }
        if (people.swing.working) {
            RB_EXPECT(people.farmer.facing == SEEDLING_FACING_UP);
            RB_EXPECT_NEAR(scene.stall_age, 1.0f, 0.0f);
            ++worked;
        }
    }
    RB_EXPECT(looked > 120 && worked > 60);
}

/* A step of any length, as after a stall of the machine, is no trouble. */
RB_TEST(seedling_scene, long_steps_reach_the_end_too) {
    const seedling_state *state = garden();
    seedling_scene        scene;
    u32                   steps = 0;
    seedling_scene_start(&scene, state, SEEN);
    while (seedling_scene_update(&scene, 100.0f) && steps < 100) {
        ++steps;
    }
    RB_EXPECT(steps < 20);
    RB_EXPECT_NEAR(seedling_scene_people(&scene).farmer.position.x, state->farmer.position.x, 0.0f);
}

/* Who comes and goes does it out of sight, however wide the window: 16:9, 950x530, 32:9. */
RB_TEST(seedling_scene, nobody_appears_in_a_wide_window) {
    const f32 half_body = 16.0f;
    const f32 seen[] = {320.0f, 475.0f, 640.0f};
    for (u32 i = 0; i < RB_ARRAY_COUNT(seen); ++i) {
        seedling_scene scene;
        seedling_scene_start(&scene, garden(), seen[i]);
        const f32       edge = seen[i] * 0.5f + half_body;
        seedling_people people = seedling_scene_people(&scene);
        RB_EXPECT(people.farmer.position.x - scene.camera.x >= edge);
        RB_EXPECT(scene.camera.x - people.customers[0].x >= edge);
        f32 elder = 0.0f;
        while (seedling_scene_update(&scene, DT)) {
            people = seedling_scene_people(&scene);
            if (people.customers[0].x > 0.0f) {
                elder = people.customers[0].x;
            }
        }
        RB_EXPECT(elder - scene.camera.x >= edge);
    }
}
