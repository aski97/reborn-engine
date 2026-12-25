/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's input layer: keys held to the direction the farmer walks. */
#include "rb_test.h"

#include "seedling_input.h"

static void feed(seedling_input *input, rb_event_type type, rb_key key) {
    seedling_input_event(input, &(rb_event){.type = type, .key = {.key = key}});
}

#define EXPECT_WALK(input, ex, ey)                                                                 \
    RB_EXPECT_VEC2_NEAR(seedling_input_controls(input).walk, ex, ey, 0.0)

RB_TEST(seedling_input, arrows_and_wasd_walk_the_same_ways) {
    const struct {
        rb_key  keys[2];
        rb_vec2 way;
    } ways[] = {{{RB_KEY_UP, RB_KEY_W}, {0.0f, -1.0f}},
                {{RB_KEY_DOWN, RB_KEY_S}, {0.0f, 1.0f}},
                {{RB_KEY_LEFT, RB_KEY_A}, {-1.0f, 0.0f}},
                {{RB_KEY_RIGHT, RB_KEY_D}, {1.0f, 0.0f}}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(ways); ++i) {
        seedling_input input = {0};
        feed(&input, RB_EVENT_KEY_PRESSED, ways[i].keys[0]);
        EXPECT_WALK(&input, ways[i].way.x, ways[i].way.y);
        /* Both together ask for it once; letting go of one keeps walking. */
        feed(&input, RB_EVENT_KEY_PRESSED, ways[i].keys[1]);
        EXPECT_WALK(&input, ways[i].way.x, ways[i].way.y);
        feed(&input, RB_EVENT_KEY_RELEASED, ways[i].keys[0]);
        EXPECT_WALK(&input, ways[i].way.x, ways[i].way.y);
        feed(&input, RB_EVENT_KEY_RELEASED, ways[i].keys[1]);
        EXPECT_WALK(&input, 0.0f, 0.0f);
    }
}

RB_TEST(seedling_input, two_keys_make_a_diagonal_and_opposite_ones_cancel) {
    seedling_input input = {0};
    feed(&input, RB_EVENT_KEY_PRESSED, RB_KEY_RIGHT);
    feed(&input, RB_EVENT_KEY_PRESSED, RB_KEY_UP);
    EXPECT_WALK(&input, 1.0f, -1.0f);
    feed(&input, RB_EVENT_KEY_PRESSED, RB_KEY_LEFT);
    EXPECT_WALK(&input, 0.0f, -1.0f);
}

RB_TEST(seedling_input, other_keys_and_events_change_nothing) {
    seedling_input input = {0};
    feed(&input, RB_EVENT_KEY_PRESSED, RB_KEY_SPACE);
    seedling_input_event(&input, &(rb_event){.type = RB_EVENT_MOUSE_MOVED, .move = {5, 5}});
    EXPECT_WALK(&input, 0.0f, 0.0f);
}
