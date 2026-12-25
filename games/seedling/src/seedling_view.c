/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The camera that follows the farmer, the farmer's walk, the garden's layers in their order. */
#include "seedling_view.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/renderer/animation.h>
#include <reborn/renderer/sprite_sheet.h>

/* ============================================================================
 * Camera
 * ========================================================================== */

/* The least of the garden a window shows, world units: x4 at 1280x720, x6 at 1920x1080. */
#define VIEW_WIDTH  320.0f
#define VIEW_HEIGHT 180.0f

/* How ready the camera is, per second: behind a farmer who walks by the speed divided by this. */
#define VIEW_FOLLOW_RATE 8.0f

/*
 * Window pixels per world unit: whole, so that every pixel of the art is as
 * large as the others. In a window smaller than the least, 1: less is shown.
 */
static f32 view_scale(rb_vec2 window) {
    f32 fit_x = window.x / VIEW_WIDTH;
    f32 fit_y = window.y / VIEW_HEIGHT;
    f32 scale = floorf(fit_x < fit_y ? fit_x : fit_y);
    return scale > 1.0f ? scale : 1.0f;
}

/* A camera there, or as near as the garden's edges allow. */
static rb_camera2d view_camera_at(rb_vec2 center, const seedling_state *state, rb_vec2 window) {
    /* A window can shrink to no pixels while the steps go on: any size will do. */
    rb_vec2 size = {window.x >= 1.0f ? window.x : VIEW_WIDTH,
                    window.y >= 1.0f ? window.y : VIEW_HEIGHT};
    size = rb_vec2_scale(size, 1.0f / view_scale(window));
    rb_camera2d camera = rb_camera2d_make(center, size);
    rb_rect     garden = {0.0f, 0.0f, (f32)state->ground.width * SEEDLING_CELL,
                          (f32)state->ground.height * SEEDLING_CELL};
    return rb_camera2d_keep_inside(&camera, window, garden);
}

void seedling_view_start(seedling_view *view, const seedling_state *state, rb_vec2 window) {
    RB_ASSERT(view != NULL && state != NULL);
    view->center = view_camera_at(state->farmer.position, state, window).center;
    view->center_previous = view->center;
}

void seedling_view_update(seedling_view *view, const seedling_state *state, rb_vec2 window,
                          f32 dt) {
    RB_ASSERT(view != NULL && state != NULL);
    view->center_previous = view->center;
    rb_vec2 center = rb_vec2_damp(view->center, state->farmer.position, VIEW_FOLLOW_RATE, dt);
    view->center = view_camera_at(center, state, window).center;
}

rb_camera2d seedling_view_camera(const seedling_view *view, const seedling_state *state,
                                 rb_vec2 window, f32 alpha) {
    RB_ASSERT(view != NULL && state != NULL);
    rb_vec2 center = rb_vec2_lerp(view->center_previous, view->center, alpha);
    /* Kept inside again: the window may have changed size since the step. */
    rb_camera2d camera = view_camera_at(center, state, window);
    /*
     * The corner on a whole pixel of the window, so every pixel of the art is:
     * in between, two tiles side by side could each round their edge its own way.
     */
    f32     scale = view_scale(window);
    rb_vec2 half = rb_vec2_scale(camera.size, 0.5f);
    rb_vec2 corner = rb_vec2_sub(camera.center, half);
    corner = (rb_vec2){roundf(corner.x * scale) / scale, roundf(corner.y * scale) / scale};
    camera.center = rb_vec2_add(corner, half);
    return camera;
}

/* ============================================================================
 * Farmer
 * ========================================================================== */

/* The farmer's sheet: for each way three cells, standing and two steps; none for the left. */
static const rb_sprite_sheet VIEW_SHEET = {
    .columns = 12, .cell_width = SEEDLING_CELL, .cell_height = SEEDLING_CELL};

#define VIEW_STANDING_DOWN 0u
#define VIEW_STANDING_UP   3u
#define VIEW_STANDING_SIDE 6u /* facing right */

/* What to add to the standing cell: a step first, so that a walk shows at once. */
static const u32          VIEW_WALK_CELLS[] = {1, 0, 2, 0};
static const rb_animation VIEW_WALK = {
    .cells = VIEW_WALK_CELLS, .cell_count = RB_ARRAY_COUNT(VIEW_WALK_CELLS), .cell_time = 0.13f};

seedling_pose seedling_view_pose(const seedling_farmer *farmer) {
    RB_ASSERT(farmer != NULL);
    u32 standing = farmer->facing == SEEDLING_FACING_DOWN ? VIEW_STANDING_DOWN
                   : farmer->facing == SEEDLING_FACING_UP ? VIEW_STANDING_UP
                                                          : VIEW_STANDING_SIDE;
    u32 step = farmer->walk_time > 0.0f ? rb_animation_cell_at(&VIEW_WALK, farmer->walk_time) : 0u;
    return (seedling_pose){.cell = standing + step,
                           .flip_x = farmer->facing == SEEDLING_FACING_LEFT};
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

void seedling_view_draw(const seedling_map *map, rb_texture farmers,
                        const seedling_farmer *previous, const seedling_state *state, f32 alpha,
                        const rb_camera2d *camera, rb_vec2 window, rb_renderer *renderer) {
    RB_ASSERT(map != NULL && previous != NULL && state != NULL && camera != NULL);
    const rb_tilemap_draw_desc shown = {.area = rb_camera2d_shown_rect(camera, window)};
    rb_renderer_set_camera(renderer, camera);
    rb_tilemap_draw_layer(map->tiles, renderer, map->ground, &shown);
    rb_tilemap_draw_layer(map->tiles, renderer, map->solid, &shown);

    /* The figure stands on the bottom of the feet's box. */
    rb_vec2       feet = rb_vec2_lerp(previous->position, state->farmer.position, alpha);
    f32           bottom = feet.y + SEEDLING_FEET.y * 0.5f;
    seedling_pose pose = seedling_view_pose(&state->farmer);
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {feet.x - SEEDLING_CELL * 0.5f, bottom - SEEDLING_CELL,
                                        SEEDLING_CELL, SEEDLING_CELL},
                               .texture = farmers,
                               .source = rb_sprite_sheet_cell_region(&VIEW_SHEET, pose.cell),
                               .flip_x = pose.flip_x,
                               .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f)});

    rb_tilemap_draw_layer(map->tiles, renderer, map->above, &shown);
}
