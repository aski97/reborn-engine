/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's input layer: platform events become the game's actions (instants:
 * the action in hand done to the cell in front) and, once per step, its controls
 * (what is held: the arrows, WASD). The rules never see a key, and a test or a
 * replay feeds them the same. Pure: the input remembers only what the events
 * told it.
 */
#ifndef SEEDLING_INPUT_H
#define SEEDLING_INPUT_H

#include <reborn/platform/platform.h>

#include "seedling_rules.h"

/* Zeroed, nothing is held and the hoe is in hand. */
typedef struct seedling_input {
    u32             held; /* a bit per walking key */
    seedling_action hand; /* chosen once, done as many times as asked for */
} seedling_input;

/*
 * Takes in `event`: a walking key updates what is held; 1 to 6 put an action in
 * hand (hoe, water, gather, plant a carrot, a tulip, a pumpkin). True with `out`
 * set when the event does the action in hand: Space or Enter, not the repeats of
 * a held key.
 */
bool seedling_input_event(seedling_input *input, const rb_event *event, seedling_action *out);

/* The controls for the next step; two opposite keys held cancel out. */
seedling_controls seedling_input_controls(const seedling_input *input);

#endif /* SEEDLING_INPUT_H */
