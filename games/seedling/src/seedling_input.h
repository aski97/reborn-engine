/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's input layer: platform events become the game's actions (instants: a
 * job to begin on the cell in front) and, once per step, its controls (what is
 * held: the arrows, WASD). The rules never see a key, and a test or a replay
 * feeds them the same.
 *
 * Space and Enter do what the cell asks for. Where it takes several things there
 * is a menu to choose from: Enter always opens it; Space plants the last seed
 * chosen, or does the only thing that can be done, and opens it when there is
 * neither. Held, Space goes on with the same work at each new cell that takes it.
 * Where something is missing, as the tool for a tree, or the land is not the
 * farmer's, they ask for it all the same: the rules refuse, and the player is told
 * why.
 * During a job neither key begins anything. The menu's widgets are here, their look
 * is the view's.
 */
#ifndef SEEDLING_INPUT_H
#define SEEDLING_INPUT_H

#include <reborn/core/memory.h>
#include <reborn/platform/platform.h>
#include <reborn/renderer/camera2d.h>
#include <reborn/ui/ui.h>

#include "seedling_rules.h"

/* Every action, planting once for each plant. */
#define SEEDLING_MAX_CHOICES (SEEDLING_ACTION_PLANT + SEEDLING_PLANT_COUNT - 1u)

/* What the player had the farmer do last, and where. */
typedef struct seedling_work {
    bool            any; /* false: nothing for a held Space to go on with */
    seedling_action action;
    seedling_spot   spot;
} seedling_work;

/* Zeroed, nothing is held, the menu is closed and nothing was chosen. */
typedef struct seedling_input {
    u32             held;      /* a bit per walking key */
    bool            pressed;   /* one was, since the last step */
    bool            menu_open; /* time stands still: the game takes no step */
    seedling_action choice;    /* the last seed chosen in the menu */
    bool            space_held;
    seedling_work   work;
    rb_ui           ui;
} seedling_input;

/* What Space would do now. */
typedef enum seedling_use {
    SEEDLING_USE_NOTHING,
    SEEDLING_USE_ACT,
    SEEDLING_USE_CHOOSE, /* it opens the menu */
    SEEDLING_USE_LACK,   /* the cell is one for the action, but something is missing */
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
 * `out` set when the player asks for something, which the rules may refuse.
 * `camera` and `window` are what the garden is seen through, for the menu's place.
 */
bool seedling_input_event(seedling_input *input, const rb_event *event, const seedling_state *state,
                          const rb_camera2d *camera, rb_vec2 window, rb_arena *frame,
                          seedling_action *out);

/*
 * Once per step, before it: true with `out` set when Space is held and the last
 * work, whichever key asked for it, can be done at the cell now in front. Never
 * again where it was just finished: a plant would be watered until the can is
 * empty.
 */
bool seedling_input_repeat(seedling_input *input, const seedling_state *state,
                           seedling_action *out);

/*
 * What Space would do, menu closed: ACT sets `out`, CHOOSE to the first that can
 * be chosen, LACK to what cannot be done, NOTHING to what the rules would refuse
 * with a reason, if there is one. NOTHING during a job.
 */
seedling_use seedling_input_use(const seedling_input *input, const seedling_state *state,
                                seedling_action *out);

/* The menu as it is now, for the events and for the view. */
void seedling_input_menu(const seedling_input *input, const seedling_state *state,
                         const rb_camera2d *camera, rb_vec2 window, rb_arena *frame,
                         seedling_menu *out);

/*
 * An action on the cell in front as the player reads it, with what is left for it
 * or what it clears: "hoe", "fill can 5/8", "carrot 6", "chop tree".
 */
rb_string seedling_input_label(const seedling_state *state, seedling_action action,
                               rb_arena *frame);

/*
 * What is missing, as the player reads it: "needs an axe", for a tool the one that
 * clears `obstacle`; empty if nothing is.
 */
rb_string seedling_input_lack_label(seedling_lack lack, seedling_obstacle obstacle);

/*
 * The window as the interface measures it. A unit is half as large as the
 * garden's, rounded up to whole pixels, so that it covers little of the garden.
 */
rb_ui_layout seedling_input_layout(const rb_camera2d *camera, rb_vec2 window);

/*
 * The controls for the next step, once per step: it forgets that a key was
 * pressed. Two opposite keys held cancel out.
 */
seedling_controls seedling_input_controls(seedling_input *input);

#endif /* SEEDLING_INPUT_H */
