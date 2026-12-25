/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's presentation layer: reads the rules' state, never changes it, and
 * draws it. It draws between the last two steps, `alpha` of the way, so motion
 * is smooth at any frame rate. What it keeps of its own is where the camera is:
 * it runs after the farmer and stops at the garden's edges, moved by the steps,
 * so a replay shows it the same.
 */
#ifndef SEEDLING_VIEW_H
#define SEEDLING_VIEW_H

#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>

#include "seedling_map.h"
#include "seedling_rules.h"

typedef struct seedling_view {
    rb_vec2 center; /* the camera's, world units */
    rb_vec2 center_previous;
} seedling_view;

/* The cell of the farmer's sheet to draw, mirrored or not. */
typedef struct seedling_pose {
    u32  cell;
    bool flip_x;
} seedling_pose;

/* The camera on the farmer at once, not on its way there. `window` in pixels. */
void seedling_view_start(seedling_view *view, const seedling_state *state, rb_vec2 window);

/* Once per step, after seedling_step: the camera runs after the farmer. */
void seedling_view_update(seedling_view *view, const seedling_state *state, rb_vec2 window, f32 dt);

/*
 * The camera to draw through, `alpha` of the way between the last two steps. It
 * covers the whole window at a whole number of window pixels per unit, the most
 * that shows at least 320x180 units, its corner on a whole pixel.
 */
rb_camera2d seedling_view_camera(const seedling_view *view, const seedling_state *state,
                                 rb_vec2 window, f32 alpha);

/* How the farmer looks: standing or at a point of its walk, the way it faces. */
seedling_pose seedling_view_pose(const seedling_farmer *farmer);

/*
 * The garden through `camera`, with the farmer, drawn from `farmers` (its
 * sheet), between `previous` and where it is now: over what is solid, under
 * what covers it. Only inside the game's `render`.
 */
void seedling_view_draw(const seedling_map *map, rb_texture farmers,
                        const seedling_farmer *previous, const seedling_state *state, f32 alpha,
                        const rb_camera2d *camera, rb_vec2 window, rb_renderer *renderer);

#endif /* SEEDLING_VIEW_H */
