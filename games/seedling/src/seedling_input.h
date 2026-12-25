/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's input layer: platform events become, once per step, the game's
 * controls (what is held: the arrows, WASD). The rules never see a key, and a
 * test or a replay feeds them the same controls. Pure: the input remembers only
 * what the events told it.
 */
#ifndef SEEDLING_INPUT_H
#define SEEDLING_INPUT_H

#include <reborn/platform/platform.h>

#include "seedling_rules.h"

/* Zeroed, nothing is held. */
typedef struct seedling_input {
    u32 held; /* a bit per walking key */
} seedling_input;

/* Takes in `event`: a walking key pressed or released updates what is held. */
void seedling_input_event(seedling_input *input, const rb_event *event);

/* The controls for the next step; two opposite keys held cancel out. */
seedling_controls seedling_input_controls(const seedling_input *input);

#endif /* SEEDLING_INPUT_H */
