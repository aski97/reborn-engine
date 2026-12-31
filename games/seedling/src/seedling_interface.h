/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What Seedling draws over the garden, in the window: what the farmer has, what Space would
 * do, the menu, the pages, what the customers say in words, what the opening scene tells. It
 * reads the rules' state and never changes it, as seedling_view.h, which draws the garden.
 */
#ifndef SEEDLING_INTERFACE_H
#define SEEDLING_INTERFACE_H

#include <reborn/renderer/camera2d.h>
#include <reborn/renderer/renderer.h>

#include "seedling_art.h"
#include "seedling_hints.h"
#include "seedling_input.h"
#include "seedling_rules.h"
#include "seedling_scene.h"
#include "seedling_texts.h"
#include "seedling_view.h"

/*
 * What is beside a text, in units, for who measures whether a text has room. In a row: the
 * picture between two spaces, the text, a space.
 */
#define SEEDLING_INTERFACE_ROW_BEFORE 3.0f
#define SEEDLING_INTERFACE_ROW_GAP    5.0f
#define SEEDLING_INTERFACE_ROW_AFTER  6.0f
/* The paper around a row that is alone in its box. */
#define SEEDLING_INTERFACE_BOX_BORDER 2.0f
/* The box of what Space does, at the most: the goods, on the same line, stay out of it. */
#define SEEDLING_INTERFACE_USE_WIDTH 160.0f
/* The words that the garden is not being saved, at the most: on a line, in the smallest window. */
#define SEEDLING_INTERFACE_UNSAVED_WIDTH 296.0f
/* The words of the opening scene, at the most, and in how many lines. */
#define SEEDLING_INTERFACE_SCENE_WIDTH 280.0f
#define SEEDLING_INTERFACE_SCENE_LINES 2u
/* The words of a hint, beside the farmer's portrait, at the most, and in how many lines. */
#define SEEDLING_INTERFACE_HINT_WIDTH 272.0f
#define SEEDLING_INTERFACE_HINT_LINES 2u
/* Between a price and its coin. */
#define SEEDLING_INTERFACE_COIN_GAP 3.0f

/* In the order they are shown, a space between one kind and the next. */
typedef enum seedling_good_kind {
    SEEDLING_GOOD_SEEDS,
    SEEDLING_GOOD_BUILDING, /* to be built */
    SEEDLING_GOOD_HARVEST,
} seedling_good_kind;

/* Something the farmer has: a picture and how many. */
typedef struct seedling_good {
    seedling_good_kind kind;
    seedling_picture   picture;
    u32                count;
    bool               chosen; /* the seeds Space plants */
} seedling_good;

/* Seeds and harvest of each plant, and the buildings. */
#define SEEDLING_MAX_GOODS (2u * (SEEDLING_PLANT_COUNT - 1u) + SEEDLING_BUILDING_COUNT - 1u)

/*
 * The seeds the farmer has, then what it can build, then the harvest: only what there is, so
 * that with many plants they are still few. The seeds chosen last stay when they run out, to be
 * seen running out. How many there are in `out`.
 */
u32 seedling_interface_get_goods(const seedling_state *state, const seedling_input *input,
                                 seedling_good out[SEEDLING_MAX_GOODS]);

/*
 * How far down from the window's top the money, the water, that the garden is not being saved and
 * `hint` reach, in pixels, for what the customers say to stay out of them.
 */
f32 seedling_interface_covered(const seedling_art *art, seedling_hint hint,
                               const seedling_state *state, const seedling_input *input,
                               const rb_camera2d *camera, rb_vec2 window,
                               const seedling_texts *texts);

/*
 * Over the garden drawn through `camera`: the customers' words; the money and the water at the
 * top left, what the farmer carries at the bottom; a page, the menu, or in a corner what
 * Space would do, what is missing for it, the job under way, or why the last thing asked was
 * refused, as long as the bubble of `view` lasts; under the money what was just earned; at the top
 * right the sign that the garden was just saved; at the top `hint`, if it is not NONE; under the
 * money, that the garden is not being saved. On the title screen its page alone, under the game's
 * name as it is at `title_time`. `covered` is seedling_interface_covered's. Only inside the game's
 * `render`.
 */
void seedling_interface_draw(const seedling_art *art, const seedling_view *view, seedling_hint hint,
                             const seedling_people *previous, const seedling_state *state,
                             const seedling_input *input, f64 title_time, f32 alpha, f32 covered,
                             const rb_camera2d *camera, rb_vec2 window, const seedling_texts *texts,
                             rb_renderer *renderer);

/*
 * In its place during the opening scene: what is told, at the top, and how to skip it; under them
 * the black it opens from.
 */
void seedling_interface_draw_scene(const seedling_art *art, const seedling_scene *scene,
                                   const seedling_tuning *tuning, const rb_camera2d *camera,
                                   rb_vec2 window, const seedling_texts *texts,
                                   rb_renderer *renderer);

#endif /* SEEDLING_INTERFACE_H */
