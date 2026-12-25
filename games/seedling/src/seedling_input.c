/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Which keys walk, and where. */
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

/*
 * Held keys as bits, set by presses and cleared by releases: the platform
 * releases every held key before it reports a lost focus, so none stays stuck.
 */
void seedling_input_event(seedling_input *input, const rb_event *event) {
    RB_ASSERT(input != NULL && event != NULL);
    if (event->type != RB_EVENT_KEY_PRESSED && event->type != RB_EVENT_KEY_RELEASED) {
        return;
    }
    for (u32 i = 0; i < RB_ARRAY_COUNT(INPUT_KEYS); ++i) {
        if (INPUT_KEYS[i].key == event->key.key) {
            u32 bit = 1u << i;
            input->held =
                event->type == RB_EVENT_KEY_PRESSED ? input->held | bit : input->held & ~bit;
        }
    }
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
