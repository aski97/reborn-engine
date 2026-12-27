/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's input layer: platform events become the game's actions (instants:
 * something done to the cell in front) and, once per step, its controls (what is
 * held: the arrows, WASD). The rules never see a key, and a test or a replay
 * feeds them the same.
 *
 * Space and Enter do what the cell asks for. Where it takes several things there
 * is a menu to choose from: Enter always opens it; Space does the last choice, or
 * the only thing that can be done, and opens it when there is neither. The menu's
 * widgets are here, their look is the view's.
 */
#ifndef SEEDLING_INPUT_H
#define SEEDLING_INPUT_H

#include <reborn/core/memory.h>
#include <reborn/platform/platform.h>
#include <reborn/renderer/camera2d.h>
#include <reborn/ui/ui.h>

#include "seedling_rules.h"

/* Hoe, water, fill, gather, and one for each plant. */
#define SEEDLING_MAX_CHOICES (SEEDLING_ACTION_PLANT + SEEDLING_PLANT_COUNT - 1u)

/* Zeroed, nothing is held, the menu is closed and nothing was chosen. */
typedef struct seedling_input {
    u32             held;      /* a bit per walking key */
    bool            menu_open; /* time stands still: the game takes no step */
    seedling_action choice;    /* the last one made in the menu */
    rb_ui           ui;
} seedling_input;

/* What Space would do now. */
typedef enum seedling_use {
    SEEDLING_USE_NOTHING,
    SEEDLING_USE_ACT,
    SEEDLING_USE_CHOOSE, /* it opens the menu */
} seedling_use;

/*
 * The menu, beside the cell in front: a button for each action the cell is for,
 * two at least, disabled when what it takes is missing. Its labels live in the
 * frame arena.
 */
typedef struct seedling_menu {
    rb_ui_list      list;                          /* empty when it is closed */
    seedling_action actions[SEEDLING_MAX_CHOICES]; /* by a widget's `action` */
    rb_rect         box;                           /* around them all, window pixels */
    rb_ui_layout    layout;
} seedling_menu;

/*
 * Takes in `event`: what is held, the menu opened, moved in and closed. True with
 * `out` set when the player does something. `camera` and `window` are what the
 * garden is seen through, for the menu's place.
 */
bool seedling_input_event(seedling_input *input, const rb_event *event, const seedling_state *state,
                          const rb_camera2d *camera, rb_vec2 window, rb_arena *frame,
                          seedling_action *out);

/* What Space would do, menu closed: ACT sets `out`, CHOOSE to the first that can be chosen. */
seedling_use seedling_input_use(const seedling_input *input, const seedling_state *state,
                                seedling_action *out);

/* The menu as it is now, for the events and for the view. */
void seedling_input_menu(const seedling_input *input, const seedling_state *state,
                         const rb_camera2d *camera, rb_vec2 window, rb_arena *frame,
                         seedling_menu *out);

/* An action as the player reads it, with what is left for it: "hoe", "fill can 5/8", "carrot 6". */
rb_string seedling_input_label(const seedling_state *state, seedling_action action,
                               rb_arena *frame);

/*
 * The window as the interface measures it. A unit is half as large as the
 * garden's, rounded up to whole pixels, so that it covers little of the garden.
 */
rb_ui_layout seedling_input_layout(const rb_camera2d *camera, rb_vec2 window);

/* The controls for the next step; two opposite keys held cancel out. */
seedling_controls seedling_input_controls(const seedling_input *input);

#endif /* SEEDLING_INPUT_H */
