/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* What moves on the title screen, by its time: the camera, who walks by, the letters. */
#include <math.h>

#include "rb_test.h"

#include "seedling_page.h"
#include "seedling_title.h"

#define DT (1.0 / 60.0)

/* 64x48 cells with a road, as the game's map. */
static const seedling_state *garden(void) {
    static seedling_state  state;
    static seedling_ground ground;
    const seedling_tuning  tuning = {.customer_speed = 40.0f, .can_doses = {8, 24, 60}};
    ground = (seedling_ground){.width = 64,
                               .height = 48,
                               .land = {{24, 16}, 16, 12},
                               .road = {224.0f, 128.0f, 512.0f, 896.0f}};
    seedling_start(&state, &tuning, &ground, (rb_vec2){520.0f, 240.0f}, 1);
    return &state;
}

/* Slow enough to read over: never faster than a farmer walks, all along its loop. */
RB_TEST(seedling_title, the_camera_goes_around_slowly) {
    const seedling_ground *ground = &garden()->ground;
    rb_vec2                last = seedling_title_center(ground, 0.0);
    for (f64 time = DT; time < 90.0; time += DT) {
        rb_vec2 now = seedling_title_center(ground, time);
        RB_EXPECT(hypotf(now.x - last.x, now.y - last.y) < 20.0f * (f32)DT);
        last = now;
    }
}

RB_TEST(seedling_title, people_walk_the_road_from_the_first_moment) {
    const seedling_state *state = garden();
    seedling_people       last = seedling_title_people(state, 0.0);
    RB_EXPECT(last.customer_count > 0);
    for (f64 time = DT; time < 60.0; time += DT) {
        seedling_people now = seedling_title_people(state, time);
        RB_EXPECT(now.customer_count > 0);
        for (u32 i = 0; i < now.customer_count; ++i) {
            const seedling_customer *customer = &now.customers[i];
            RB_EXPECT(customer->x >= 128.0f && customer->x <= 896.0f);
            RB_EXPECT(seedling_view_customer_say(customer, true) == SEEDLING_SAY_NOTHING);
            for (u32 other = 0; other < last.customer_count; ++other) {
                if (last.customers[other].id == customer->id) {
                    RB_EXPECT_NEAR(customer->x - last.customers[other].x, 40.0f * (f32)DT, 1e-2f);
                }
            }
        }
        last = now;
    }
}

RB_TEST(seedling_title, without_a_road_nobody_walks) {
    static seedling_state state;
    state = *garden();
    state.ground.road = (seedling_road){0};
    RB_EXPECT_EQ_UINT(seedling_title_people(&state, 5.0).customer_count, 0);
}

/* A cloud's shadow is back from the other side only when it is hidden. */
RB_TEST(seedling_title, clouds_never_jump_in_sight) {
    const seedling_ground *ground = &garden()->ground;
    for (u32 i = 0; i < SEEDLING_TITLE_CLOUDS; ++i) {
        rb_rect last = seedling_title_cloud(ground, i, 0.0);
        for (f64 time = DT; time < 120.0; time += DT) {
            rb_rect now = seedling_title_cloud(ground, i, time);
            if (now.x < last.x) {
                RB_EXPECT(last.x > 64.0f * SEEDLING_CELL - 1.0f && now.x + now.width < 1.0f);
            }
            last = now;
        }
    }
}

/* All underground at first; then up, in their order, and never out of the logo's room. */
RB_TEST(seedling_title, the_letters_grow_one_after_the_other) {
    const f32 left = seedling_title_get_piece(0, 60.0).rect.x;
    f32       last = 0.0f;
    for (u32 i = 0; i < SEEDLING_TITLE_PIECES; ++i) {
        RB_EXPECT_NEAR(seedling_title_get_piece(i, 0.0).rect.height, 0.0f, 1e-3f);
        seedling_title_piece piece = seedling_title_get_piece(i, 60.0);
        RB_EXPECT_NEAR(piece.rect.height, SEEDLING_PIECES[piece.piece].source.height, 1e-3f);
        if (i + 1 < SEEDLING_TITLE_PIECES) {
            RB_EXPECT(piece.rect.x >= last);
            last = piece.rect.x + piece.rect.width;
        }
    }
    RB_EXPECT_NEAR(last, SEEDLING_PAGE_LOGO_WIDTH - left, 1e-3f); /* in the middle */
    for (f64 time = 0.0; time < 8.0; time += DT) {
        for (u32 i = 0; i < SEEDLING_TITLE_PIECES; ++i) {
            rb_rect rect = seedling_title_get_piece(i, time).rect;
            RB_EXPECT(rect.y >= 0.0f && rect.height >= 0.0f);
            if (i > 0 && i + 1 < SEEDLING_TITLE_PIECES && time < 1.0) {
                RB_EXPECT(rect.height <= seedling_title_get_piece(i - 1, time).rect.height + 3.0f);
            }
        }
    }
}
