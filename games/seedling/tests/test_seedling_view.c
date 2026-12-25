/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's view: where the camera is, how the farmer looks. No window. */
#include "rb_test.h"

#include "seedling_view.h"

#include <math.h>

#define DT (1.0f / 60.0f)

static const seedling_tuning TUNING = {.walk_speed = 72.0f};

static const rb_vec2 WINDOW = {1280.0f, 720.0f};

/* The size of the real garden, 768x512 units, nothing solid in it. */
static seedling_state garden(rb_vec2 start) {
    seedling_ground ground = {.width = 48, .height = 32};
    seedling_state  state;
    seedling_start(&state, &TUNING, &ground, start);
    return state;
}

static rb_camera2d camera_on(rb_vec2 farmer, rb_vec2 window) {
    seedling_state state = garden(farmer);
    seedling_view  view;
    seedling_view_start(&view, &state, window);
    return seedling_view_camera(&view, &state, window, 1.0f);
}

/* ============================================================================
 * Camera
 * ========================================================================== */

/* A whole number of pixels a unit, no bars: in between, more of the garden is seen. */
RB_TEST(seedling_view, the_camera_covers_the_window_at_a_whole_scale) {
    const struct {
        rb_vec2 window;
        rb_vec2 shown;
    } cases[] = {{{1280.0f, 720.0f}, {320.0f, 180.0f}},
                 {{1920.0f, 1080.0f}, {320.0f, 180.0f}},
                 {{1366.0f, 768.0f}, {341.5f, 192.0f}},
                 {{1000.0f, 900.0f}, {333.333f, 300.0f}},
                 {{200.0f, 100.0f}, {200.0f, 100.0f}}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        rb_camera2d camera = camera_on((rb_vec2){384.0f, 256.0f}, cases[i].window);
        rb_rect     shown = rb_camera2d_shown_rect(&camera, cases[i].window);
        RB_EXPECT_NEAR(shown.width, cases[i].shown.x, 1e-2f);
        RB_EXPECT_NEAR(shown.height, cases[i].shown.y, 1e-2f);
        /* No bars: the window's own corner is the area's. */
        rb_vec2 corner = rb_camera2d_screen_to_world(&camera, cases[i].window, (rb_vec2){0, 0});
        RB_EXPECT_VEC2_NEAR(corner, shown.x, shown.y, 1e-3f);
    }
}

RB_TEST(seedling_view, the_camera_starts_on_the_farmer_inside_the_garden) {
    RB_EXPECT_VEC2_NEAR(camera_on((rb_vec2){360.0f, 192.0f}, WINDOW).center, 360.0f, 192.0f, 1e-3f);
    RB_EXPECT_VEC2_NEAR(camera_on((rb_vec2){20.0f, 500.0f}, WINDOW).center, 160.0f, 422.0f, 1e-3f);
}

/* At 72 units a second and a rate of 8 it stays about 72 / 8 behind, then arrives. */
RB_TEST(seedling_view, the_camera_runs_after_the_farmer) {
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_view  view;
    seedling_view_start(&view, &state, WINDOW);
    seedling_controls right = {.walk = {1.0f, 0.0f}};
    for (u32 i = 0; i < 90; ++i) {
        seedling_step(&state, &right, DT);
        seedling_view_update(&view, &state, WINDOW, DT);
    }
    RB_EXPECT_NEAR(state.farmer.position.x - view.center.x, 9.0f, 1.0f);
    for (u32 i = 0; i < 90; ++i) {
        seedling_view_update(&view, &state, WINDOW, DT);
    }
    RB_EXPECT_NEAR(state.farmer.position.x - view.center.x, 0.0f, 0.01f);
}

/* It never waits past the edge: the farmer coming back moves it at once. */
RB_TEST(seedling_view, the_camera_stops_at_the_edge_and_leaves_it_at_once) {
    seedling_state state = garden((rb_vec2){40.0f, 256.0f});
    seedling_view  view;
    seedling_view_start(&view, &state, WINDOW);
    seedling_view_update(&view, &state, WINDOW, DT);
    RB_EXPECT_NEAR(view.center.x, 160.0f, 1e-3f);
    state.farmer.position.x = 170.0f;
    seedling_view_update(&view, &state, WINDOW, DT);
    RB_EXPECT(view.center.x > 160.5f);
}

/* Between two steps, on a pixel of the window: a quarter of a unit at x4. */
RB_TEST(seedling_view, the_camera_is_drawn_on_whole_pixels) {
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_view  view = {.center_previous = {300.0f, 256.0f}, .center = {301.3f, 256.0f}};
    rb_camera2d    camera = seedling_view_camera(&view, &state, WINDOW, 0.5f);
    RB_EXPECT_VEC2_NEAR(camera.center, 300.75f, 256.0f, 1e-4f);
}

/* Drawing goes from where the last step found the camera to where it left it. */
RB_TEST(seedling_view, each_step_keeps_where_the_camera_was) {
    seedling_state state = garden((rb_vec2){300.0f, 256.0f});
    seedling_view  view;
    seedling_view_start(&view, &state, WINDOW);
    state.farmer.position.x = 340.0f;
    for (u32 i = 0; i < 3; ++i) {
        f32 before = view.center.x;
        seedling_view_update(&view, &state, WINDOW, DT);
        RB_EXPECT_NEAR(view.center_previous.x, before, 0.0f);
        RB_EXPECT(view.center.x > before);
    }
}

/*
 * Resized after the step to a size that is odd at its scale, x3: more is shown,
 * still nothing past the garden's edge, and the corner on a whole pixel.
 */
RB_TEST(seedling_view, a_window_resized_since_the_step_shows_the_garden_only) {
    const rb_vec2  resized = {1001.0f, 721.0f};
    seedling_state state = garden((rb_vec2){40.0f, 256.0f});
    seedling_view  view;
    seedling_view_start(&view, &state, WINDOW);
    rb_camera2d camera = seedling_view_camera(&view, &state, resized, 1.0f);
    rb_rect     shown = rb_camera2d_shown_rect(&camera, resized);
    RB_EXPECT_NEAR(shown.x, 0.0f, 1e-3f);
    RB_EXPECT_NEAR(shown.y * 3.0f, roundf(shown.y * 3.0f), 1e-3f);
}

/* A window shrunk to its title bar still has a camera: the steps go on. */
RB_TEST(seedling_view, a_window_without_pixels_keeps_a_camera) {
    rb_camera2d camera = camera_on((rb_vec2){300.0f, 256.0f}, (rb_vec2){0.0f, 0.0f});
    RB_EXPECT(isfinite(camera.center.x) && camera.size.x > 0.0f && camera.size.y > 0.0f);
}

/* ============================================================================
 * Farmer
 * ========================================================================== */

RB_TEST(seedling_view, the_farmer_stands_facing_each_way) {
    const struct {
        seedling_facing facing;
        seedling_pose   pose;
    } cases[] = {{SEEDLING_FACING_DOWN, {0, false}},
                 {SEEDLING_FACING_UP, {3, false}},
                 {SEEDLING_FACING_RIGHT, {6, false}},
                 {SEEDLING_FACING_LEFT, {6, true}}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        seedling_pose pose = seedling_view_pose(&(seedling_farmer){.facing = cases[i].facing});
        RB_EXPECT_EQ_UINT(pose.cell, cases[i].pose.cell);
        RB_EXPECT(pose.flip_x == cases[i].pose.flip_x);
    }
}

/* A step as soon as the walk begins, then standing, the other step, standing. */
RB_TEST(seedling_view, the_farmer_walks_in_its_own_cells) {
    const u32 cells[] = {4, 3, 5, 3, 4};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cells); ++i) {
        seedling_farmer farmer = {.facing = SEEDLING_FACING_UP, .walk_time = DT + (f32)i * 0.13f};
        RB_EXPECT_EQ_UINT(seedling_view_pose(&farmer).cell, cells[i]);
    }
}
