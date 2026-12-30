/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What Seedling draws over the garden, in the window: what the farmer has, what Space would
 * do, the menu, the pages of the stall and of the shop, what the customers say in words. It
 * reads the rules' state and never changes it, as seedling_view.h, which draws the garden.
 */
#ifndef SEEDLING_INTERFACE_H
#define SEEDLING_INTERFACE_H

#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>

#include "seedling_art.h"
#include "seedling_input.h"
#include "seedling_rules.h"
#include "seedling_view.h"

/* Something the farmer has: a picture and how many. */
typedef struct seedling_good {
    seedling_picture picture;
    u32              count;
    bool             harvest; /* or else seeds */
    bool             chosen;  /* the seeds Space plants */
} seedling_good;

/* Seeds and harvest of each plant. */
#define SEEDLING_MAX_GOODS (2u * (SEEDLING_PLANT_COUNT - 1u))

/*
 * The seeds the farmer has, then the harvest, each in the plants' order: only what there is, so
 * that with many plants they are still few. The seeds chosen last stay when they run out, to be
 * seen running out. How many there are in `out`.
 */
u32 seedling_interface_get_goods(const seedling_state *state, const seedling_input *input,
                                 seedling_good out[SEEDLING_MAX_GOODS]);

/*
 * Over the garden drawn through `camera`: the customers' words; the money and the water at the
 * top left, the seeds and the harvest at the bottom; a page, the menu, or in a corner what
 * Space would do, what is missing for it, the job under way, or why the last thing asked was
 * refused, as long as `bubble` lasts. Only inside the game's `render`.
 */
void seedling_interface_draw(const seedling_art *art, const seedling_bubble *bubble,
                             const seedling_people *previous, const seedling_state *state,
                             const seedling_input *input, f32 alpha, const rb_camera2d *camera,
                             rb_vec2 window, rb_arena *frame, rb_renderer *renderer);

#endif /* SEEDLING_INTERFACE_H */
