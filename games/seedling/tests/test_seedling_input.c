/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's input layer: keys held to the direction the farmer walks, keys pressed to actions. */
#include "rb_test.h"

#include "seedling_input.h"

static void feed(seedling_input *input, rb_event_type type, rb_key key) {
    seedling_action action;
    seedling_input_event(input, &(rb_event){.type = type, .key = {.key = key}}, &action);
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
    seedling_input  input = {0};
    seedling_action action;
    feed(&input, RB_EVENT_KEY_PRESSED, RB_KEY_SPACE);
    feed(&input, RB_EVENT_KEY_PRESSED, RB_KEY_7);
    RB_EXPECT(!seedling_input_event(
        &input, &(rb_event){.type = RB_EVENT_MOUSE_MOVED, .move = {5, 5}}, &action));
    RB_EXPECT(input.hand.type == SEEDLING_ACTION_HOE);
    EXPECT_WALK(&input, 0.0f, 0.0f);
}

/* Chosen once, done at every press: not at the repeats of a held key, nor when it comes up. */
RB_TEST(seedling_input, a_number_puts_an_action_in_hand_and_space_does_it) {
    const struct {
        rb_key          key;
        seedling_action action;
    } choices[] = {{RB_KEY_2, {SEEDLING_ACTION_WATER, SEEDLING_PLANT_NONE}},
                   {RB_KEY_3, {SEEDLING_ACTION_GATHER, SEEDLING_PLANT_NONE}},
                   {RB_KEY_4, {SEEDLING_ACTION_PLANT, SEEDLING_PLANT_CARROT}},
                   {RB_KEY_5, {SEEDLING_ACTION_PLANT, SEEDLING_PLANT_TULIP}},
                   {RB_KEY_6, {SEEDLING_ACTION_PLANT, SEEDLING_PLANT_PUMPKIN}},
                   {RB_KEY_1, {SEEDLING_ACTION_HOE, SEEDLING_PLANT_NONE}}};
    static const rb_key DOES[] = {RB_KEY_SPACE, RB_KEY_ENTER};
    seedling_input      input = {0};
    for (u32 i = 0; i < RB_ARRAY_COUNT(choices); ++i) {
        rb_event        event = {.type = RB_EVENT_KEY_PRESSED, .key = {.key = choices[i].key}};
        seedling_action action;
        RB_EXPECT(!seedling_input_event(&input, &event, &action));
        for (u32 j = 0; j < RB_ARRAY_COUNT(DOES); ++j) {
            event = (rb_event){.type = RB_EVENT_KEY_PRESSED, .key = {.key = DOES[j]}};
            action = (seedling_action){0};
            RB_EXPECT(seedling_input_event(&input, &event, &action));
            RB_EXPECT(action.type == choices[i].action.type);
            RB_EXPECT(action.plant == choices[i].action.plant);
            event.key.repeat = true;
            RB_EXPECT(!seedling_input_event(&input, &event, &action));
            event = (rb_event){.type = RB_EVENT_KEY_RELEASED, .key = {.key = DOES[j]}};
            RB_EXPECT(!seedling_input_event(&input, &event, &action));
        }
    }
}
