/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Which keys walk and where, which choose an action, which do it. */
#include "seedling_input.h"

#include <reborn/core/assert.h>

typedef struct input_key {
    rb_key  key;
    rb_vec2 way;
} input_key;

/* A key's bit in `held` is its place here. */
static const input_key INPUT_KEYS[] = {
    {RB_KEY_UP, {0.0f, -1.0f}},   {RB_KEY_W, {0.0f, -1.0f}},    {RB_KEY_DOWN, {0.0f, 1.0f}},
    {RB_KEY_S, {0.0f, 1.0f}},     {RB_KEY_LEFT, {-1.0f, 0.0f}}, {RB_KEY_A, {-1.0f, 0.0f}},
    {RB_KEY_RIGHT, {1.0f, 0.0f}}, {RB_KEY_D, {1.0f, 0.0f}},
};

typedef struct input_choice {
    rb_key          key;
    seedling_action action;
} input_choice;

static const input_choice INPUT_CHOICES[] = {
    {RB_KEY_1, {.type = SEEDLING_ACTION_HOE}},
    {RB_KEY_2, {.type = SEEDLING_ACTION_WATER}},
    {RB_KEY_3, {.type = SEEDLING_ACTION_GATHER}},
    {RB_KEY_4, {.type = SEEDLING_ACTION_PLANT, .plant = SEEDLING_PLANT_CARROT}},
    {RB_KEY_5, {.type = SEEDLING_ACTION_PLANT, .plant = SEEDLING_PLANT_TULIP}},
    {RB_KEY_6, {.type = SEEDLING_ACTION_PLANT, .plant = SEEDLING_PLANT_PUMPKIN}},
};

/*
 * Held keys as bits, set by presses and cleared by releases: the platform
 * releases every held key before it reports a lost focus, so none stays stuck.
 */
bool seedling_input_event(seedling_input *input, const rb_event *event, seedling_action *out) {
    RB_ASSERT(input != NULL && event != NULL && out != NULL);
    if (event->type != RB_EVENT_KEY_PRESSED && event->type != RB_EVENT_KEY_RELEASED) {
        return false;
    }
    for (u32 i = 0; i < RB_ARRAY_COUNT(INPUT_KEYS); ++i) {
        if (INPUT_KEYS[i].key == event->key.key) {
            u32 bit = 1u << i;
            input->held =
                event->type == RB_EVENT_KEY_PRESSED ? input->held | bit : input->held & ~bit;
        }
    }
    if (event->type == RB_EVENT_KEY_RELEASED || event->key.repeat) {
        return false;
    }
    for (u32 i = 0; i < RB_ARRAY_COUNT(INPUT_CHOICES); ++i) {
        if (INPUT_CHOICES[i].key == event->key.key) {
            input->hand = INPUT_CHOICES[i].action;
        }
    }
    if (event->key.key != RB_KEY_SPACE && event->key.key != RB_KEY_ENTER) {
        return false;
    }
    *out = input->hand;
    return true;
}

seedling_controls seedling_input_controls(const seedling_input *input) {
    RB_ASSERT(input != NULL);
    rb_vec2 walk = {0.0f, 0.0f};
    for (u32 i = 0; i < RB_ARRAY_COUNT(INPUT_KEYS); ++i) {
        if ((input->held & (1u << i)) != 0) {
            walk = rb_vec2_add(walk, INPUT_KEYS[i].way);
        }
    }
    /* An arrow and its letter together ask for the same thing once. */
    return (seedling_controls){
        .walk = {rb_clamp(walk.x, -1.0f, 1.0f), rb_clamp(walk.y, -1.0f, 1.0f)}};
}
