/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What moves on the title screen: the camera's round over the garden, who walks by on the road,
 * the butterflies, the shadows of the clouds, the game's name that grows from the soil letter
 * after letter. Each is where the screen's `time` says, in seconds of the steps since it
 * opened: nothing is kept, the rules know nothing of it, and a replay shows it the same.
 */
#ifndef SEEDLING_TITLE_H
#define SEEDLING_TITLE_H

#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>

#include "seedling_art.h"
#include "seedling_rules.h"
#include "seedling_view.h"

/* Where the camera looks: a slow loop between the farmer's first land and the road, world units. */
rb_vec2 seedling_title_center(const seedling_ground *ground, f64 time);

/*
 * The farmer where the rules have it, and customers of nobody's who walk the road from end to
 * end, for seedling_view_draw. None without a road.
 */
seedling_people seedling_title_people(const seedling_state *state, f64 time);

#define SEEDLING_TITLE_BUTTERFLIES 9u

typedef struct seedling_butterfly {
    rb_vec2 at;    /* its middle, world units */
    bool    open;  /* its wings */
    u32     color; /* below SEEDLING_TITLE_COLORS */
} seedling_butterfly;

#define SEEDLING_TITLE_COLORS 4u

seedling_butterfly seedling_title_butterfly(const seedling_ground *ground, u32 index, f64 time);

#define SEEDLING_TITLE_CLOUDS 8u

/* The shadow of a cloud, in world units: past one side of the garden it comes back on the other. */
rb_rect seedling_title_cloud(const seedling_ground *ground, u32 index, f64 time);

/* The letters, then the sprout on the I. */
#define SEEDLING_TITLE_PIECES 9u

typedef struct seedling_title_piece {
    seedling_piece piece;
    rb_rect        rect; /* from the logo's top left, in pixels of the art; no height: not up yet */
} seedling_title_piece;

/* One of them at `time`, of the logo as large as SEEDLING_PAGE_LOGO_*. */
seedling_title_piece seedling_title_get_piece(u32 index, f64 time);

/* The clouds' shadows and the butterflies, over the garden drawn through `camera`. */
void seedling_title_draw_air(const seedling_art *art, const seedling_ground *ground,
                             const rb_camera2d *camera, f64 time, rb_renderer *renderer);

/* The game's name in `rect`, window pixels: seedling_page's `logo`. */
void seedling_title_draw_logo(const seedling_art *art, rb_rect rect, f64 time,
                              rb_renderer *renderer);

#endif /* SEEDLING_TITLE_H */
