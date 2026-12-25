/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * 2D camera: the field, the projection, the size of a pixel, from screen to
 * world and back, fitting, zooming, blending, bounds. Pure math, no window.
 */
#include "rb_test.h"

#include <reborn/renderer/camera2d.h>

#include <math.h>

#include "renderer/camera2d_internal.h"

#define EXPECT_VEC2_NEAR(v, ex, ey) RB_EXPECT_VEC2_NEAR(v, ex, ey, 1e-4)

#define EXPECT_FIELD(f, ex, ey, ew, eh)                                                            \
    do {                                                                                           \
        RB_EXPECT_EQ_UINT((f).x, (ex));                                                            \
        RB_EXPECT_EQ_UINT((f).y, (ey));                                                            \
        RB_EXPECT_EQ_UINT((f).width, (ew));                                                        \
        RB_EXPECT_EQ_UINT((f).height, (eh));                                                       \
    } while (0)

/* Blink's field: 16 x 9 units centered on (8, 4.5), so (0, 0) is its top-left corner. */
static rb_camera2d blink_camera(void) {
    return rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
}

static rb_vec2 transform(rb_mat4 m, rb_vec2 p) {
    return (rb_vec2){
        m.m[0] * p.x + m.m[4] * p.y + m.m[12],
        m.m[1] * p.x + m.m[5] * p.y + m.m[13],
    };
}

RB_TEST(camera2d, make_sets_zoom_to_one) {
    rb_camera2d camera = blink_camera();
    EXPECT_VEC2_NEAR(camera.center, 8.0f, 4.5f);
    EXPECT_VEC2_NEAR(camera.size, 16.0f, 9.0f);
    RB_EXPECT_NEAR(camera.zoom, 1.0f, 1e-7f);
}

/* ============================================================================
 * Field
 * ========================================================================== */

RB_TEST(camera2d, field_fills_a_window_of_the_same_aspect) {
    rb_camera2d camera = blink_camera();
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1280, 720), 0, 0, 1280, 720);
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1920, 1080), 0, 0, 1920, 1080);
}

/* 5:4: the width limits, 304 pixels left in height, split above and below. */
RB_TEST(camera2d, field_gets_bars_above_and_below_on_a_taller_window) {
    rb_camera2d camera = blink_camera();
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1280, 1024), 0, 152, 1280, 720);
}

RB_TEST(camera2d, field_gets_bars_at_the_sides_on_a_wider_window) {
    rb_camera2d camera = blink_camera();
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1600, 720), 160, 0, 1280, 720);
}

/* 1000 * 9/16 = 562.5: rounded to 563, the odd pixel left goes to the bottom bar. */
RB_TEST(camera2d, field_is_rounded_to_whole_pixels) {
    rb_camera2d camera = blink_camera();
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1000, 720), 0, 78, 1000, 563);
}

/* Zoom changes what is shown inside the field, not where the field is. */
RB_TEST(camera2d, field_ignores_zoom) {
    rb_camera2d camera = blink_camera();
    camera.zoom = 3.0f;
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1280, 1024), 0, 152, 1280, 720);
}

RB_TEST(camera2d, field_of_an_empty_target_is_empty) {
    rb_camera2d camera = blink_camera();
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 0, 0), 0, 0, 0, 0);
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 0, 720), 0, 360, 0, 0);
}

/* ============================================================================
 * Pixel size
 * ========================================================================== */

/* 16 units over 1600 pixels: a pixel is a hundredth of a unit. */
RB_TEST(camera2d, pixel_size_is_the_world_one_pixel_covers) {
    rb_camera2d camera = blink_camera();
    RB_EXPECT_NEAR(rb_camera2d_pixel_size(&camera, 1600, 900), 0.01f, 1e-7f);
}

/* Twice the zoom, half the world in the same pixels. */
RB_TEST(camera2d, pixel_size_follows_zoom) {
    rb_camera2d camera = blink_camera();
    camera.zoom = 2.0f;
    RB_EXPECT_NEAR(rb_camera2d_pixel_size(&camera, 1600, 900), 0.005f, 1e-7f);
}

/* The bars add no world: the pixel is the field's, not the window's. */
RB_TEST(camera2d, pixel_size_ignores_the_bars) {
    rb_camera2d camera = blink_camera();
    RB_EXPECT_NEAR(rb_camera2d_pixel_size(&camera, 1600, 1200), 0.01f, 1e-7f);
}

/* 1001 pixels for 16 units, whatever the 563.06 down are rounded to. */
RB_TEST(camera2d, pixel_size_ignores_the_fields_rounding) {
    rb_camera2d camera = blink_camera();
    RB_EXPECT_NEAR(rb_camera2d_pixel_size(&camera, 1001, 720), 16.0f / 1001.0f, 1e-7f);
}

RB_TEST(camera2d, pixel_size_of_an_empty_field_is_zero) {
    rb_camera2d camera = blink_camera();
    RB_EXPECT(rb_camera2d_pixel_size(&camera, 0, 720) == 0.0f);
}

/* ============================================================================
 * Projection
 * ========================================================================== */

RB_TEST(camera2d, projection_maps_the_area_shown_onto_the_field) {
    rb_camera2d camera = blink_camera();
    rb_mat4     m = rb_camera2d_projection(&camera, 1600, 900);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){0.0f, 0.0f}), -1.0f, -1.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){16.0f, 9.0f}), 1.0f, 1.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){8.0f, 4.5f}), 0.0f, 0.0f);
}

/* Zoom 2 shows 8 x 4.5 units around the center: (4, 2.25) is the new top-left corner. */
RB_TEST(camera2d, projection_zooms_around_the_center) {
    rb_camera2d camera = blink_camera();
    camera.zoom = 2.0f;
    rb_mat4 m = rb_camera2d_projection(&camera, 1600, 900);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){4.0f, 2.25f}), -1.0f, -1.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){12.0f, 6.75f}), 1.0f, 1.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){8.0f, 4.5f}), 0.0f, 0.0f);
}

RB_TEST(camera2d, projection_follows_the_center) {
    rb_camera2d camera = blink_camera();
    camera.center = (rb_vec2){100.0f, -50.0f};
    rb_mat4 m = rb_camera2d_projection(&camera, 1600, 900);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){100.0f, -50.0f}), 0.0f, 0.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){92.0f, -54.5f}), -1.0f, -1.0f);
}

/* ============================================================================
 * Screen to world
 * ========================================================================== */

/* 1280 x 1024: the field is 1280 x 720 at y 152, 80 pixels per unit. */
RB_TEST(camera2d, screen_to_world_inverts_the_field) {
    rb_camera2d camera = blink_camera();
    rb_vec2     target = {1280.0f, 1024.0f};
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&camera, target, (rb_vec2){0.0f, 152.0f}), 0.0f,
                     0.0f);
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&camera, target, (rb_vec2){640.0f, 512.0f}), 8.0f,
                     4.5f);
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&camera, target, (rb_vec2){1280.0f, 872.0f}),
                     16.0f, 9.0f);
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&camera, target, (rb_vec2){120.0f, 192.0f}), 1.5f,
                     0.5f);
}

/* The top bar is above the field: outside the area shown, y negative. */
RB_TEST(camera2d, screen_to_world_on_a_bar_is_outside_the_area) {
    rb_camera2d camera = blink_camera();
    rb_vec2     world =
        rb_camera2d_screen_to_world(&camera, (rb_vec2){1280.0f, 1024.0f}, (rb_vec2){640.0f, 72.0f});
    EXPECT_VEC2_NEAR(world, 8.0f, -1.0f);
}

RB_TEST(camera2d, screen_to_world_follows_zoom) {
    rb_camera2d camera = blink_camera();
    camera.zoom = 2.0f;
    rb_vec2 target = {1280.0f, 720.0f};
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&camera, target, (rb_vec2){0.0f, 0.0f}), 4.0f,
                     2.25f);
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&camera, target, (rb_vec2){640.0f, 360.0f}), 8.0f,
                     4.5f);
}

RB_TEST(camera2d, screen_to_world_without_pixels_returns_the_center) {
    rb_camera2d camera = blink_camera();
    camera.center = (rb_vec2){3.0f, 7.0f};
    EXPECT_VEC2_NEAR(
        rb_camera2d_screen_to_world(&camera, (rb_vec2){0.0f, 0.0f}, (rb_vec2){10.0f, 10.0f}), 3.0f,
        7.0f);
    EXPECT_VEC2_NEAR(
        rb_camera2d_screen_to_world(&camera, (rb_vec2){-5.0f, 720.0f}, (rb_vec2){10.0f, 10.0f}),
        3.0f, 7.0f);
}

/* ============================================================================
 * World to screen
 * ========================================================================== */

/* The same 1280 x 1024 window as above, read the other way. */
RB_TEST(camera2d, world_to_screen_inverts_screen_to_world) {
    rb_camera2d camera = blink_camera();
    rb_vec2     target = {1280.0f, 1024.0f};
    EXPECT_VEC2_NEAR(rb_camera2d_world_to_screen(&camera, target, (rb_vec2){0.0f, 0.0f}), 0.0f,
                     152.0f);
    EXPECT_VEC2_NEAR(rb_camera2d_world_to_screen(&camera, target, (rb_vec2){8.0f, 4.5f}), 640.0f,
                     512.0f);
    EXPECT_VEC2_NEAR(rb_camera2d_world_to_screen(&camera, target, (rb_vec2){1.5f, 0.5f}), 120.0f,
                     192.0f);
    rb_vec2 point = {3.25f, 7.75f};
    rb_vec2 back = rb_camera2d_screen_to_world(&camera, target,
                                               rb_camera2d_world_to_screen(&camera, target, point));
    EXPECT_VEC2_NEAR(back, point.x, point.y);
}

RB_TEST(camera2d, world_to_screen_follows_zoom) {
    rb_camera2d camera = blink_camera();
    camera.zoom = 2.0f;
    rb_vec2 target = {1280.0f, 720.0f};
    EXPECT_VEC2_NEAR(rb_camera2d_world_to_screen(&camera, target, (rb_vec2){4.0f, 2.25f}), 0.0f,
                     0.0f);
    EXPECT_VEC2_NEAR(rb_camera2d_world_to_screen(&camera, target, (rb_vec2){8.0f, 4.5f}), 640.0f,
                     360.0f);
}

/* The same point through the renderer's matrix and through the mouse's conversion. */
RB_TEST(camera2d, projection_and_world_to_screen_agree_where_the_field_rounds) {
    rb_camera2d camera = blink_camera();
    camera.zoom = 1.7f;
    rb_mat4 m = rb_camera2d_projection(&camera, 1000, 720);
    rb_vec2 point = {3.25f, 7.75f};
    rb_vec2 ndc = transform(m, point);
    rb_vec2 pixel = rb_camera2d_world_to_screen(&camera, (rb_vec2){1000.0f, 720.0f}, point);
    RB_EXPECT_NEAR((ndc.x + 1.0f) * 500.0f, pixel.x, 1e-3f);
    RB_EXPECT_NEAR((ndc.y + 1.0f) * 360.0f, pixel.y, 1e-3f);
}

RB_TEST(camera2d, world_to_screen_without_pixels_returns_the_origin) {
    rb_camera2d camera = blink_camera();
    EXPECT_VEC2_NEAR(
        rb_camera2d_world_to_screen(&camera, (rb_vec2){0.0f, 0.0f}, (rb_vec2){8.0f, 4.5f}), 0.0f,
        0.0f);
}

/* ============================================================================
 * Area shown
 * ========================================================================== */

#define EXPECT_RECT(r, ex, ey, ew, eh) RB_EXPECT_RECT_NEAR(r, ex, ey, ew, eh, 1e-4f)

/* 5:4: the bars above and below show nothing of the world. */
RB_TEST(camera2d, shown_rect_is_the_design_area_without_the_bars) {
    rb_camera2d camera = blink_camera();
    EXPECT_RECT(rb_camera2d_shown_rect(&camera, (rb_vec2){1280.0f, 1024.0f}), 0.0f, 0.0f, 16.0f,
                9.0f);
}

RB_TEST(camera2d, shown_rect_follows_zoom_and_center) {
    rb_camera2d camera = blink_camera();
    camera.zoom = 2.0f;
    camera.center = (rb_vec2){10.0f, 5.0f};
    EXPECT_RECT(rb_camera2d_shown_rect(&camera, (rb_vec2){1280.0f, 720.0f}), 6.0f, 2.75f, 8.0f,
                4.5f);
}

/* The field's corners are the area's: where the field rounds, the area follows it. */
RB_TEST(camera2d, shown_rect_agrees_with_screen_to_world_where_the_field_rounds) {
    rb_camera2d       camera = blink_camera();
    rb_vec2           target = {1000.0f, 721.0f};
    rb_camera2d_field field = rb_camera2d_field_rect(&camera, 1000, 721);
    camera.zoom = 1.7f;
    rb_rect shown = rb_camera2d_shown_rect(&camera, target);
    rb_vec2 first =
        rb_camera2d_screen_to_world(&camera, target, (rb_vec2){(f32)field.x, (f32)field.y});
    rb_vec2 last = rb_camera2d_screen_to_world(
        &camera, target,
        (rb_vec2){(f32)(field.x + (i32)field.width), (f32)(field.y + (i32)field.height)});
    EXPECT_RECT(shown, first.x, first.y, last.x - first.x, last.y - first.y);
}

RB_TEST(camera2d, shown_rect_without_pixels_is_the_size_around_the_center) {
    rb_camera2d camera = blink_camera();
    camera.zoom = 2.0f;
    EXPECT_RECT(rb_camera2d_shown_rect(&camera, (rb_vec2){0.0f, 0.0f}), 4.0f, 2.25f, 8.0f, 4.5f);
    EXPECT_RECT(rb_camera2d_shown_rect(&camera, (rb_vec2){NAN, 720.0f}), 4.0f, 2.25f, 8.0f, 4.5f);
}

/* ============================================================================
 * Viewport
 * ========================================================================== */

/* A 16:9 field inside a 640x360 viewport at (100, 50): it fills it, wherever the window is. */
RB_TEST(camera2d, field_fills_its_viewport) {
    rb_camera2d camera = blink_camera();
    camera.viewport = (rb_rect){100.0f, 50.0f, 640.0f, 360.0f};
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1600, 900), 100, 50, 640, 360);
}

/* 400x360 is narrower than 16:9: 400x225, the 135 rows left split above and below. */
RB_TEST(camera2d, field_gets_bars_inside_its_viewport) {
    rb_camera2d camera = blink_camera();
    camera.viewport = (rb_rect){100.0f, 50.0f, 400.0f, 360.0f};
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1600, 900), 100, 117, 400, 225);
}

/*
 * Each edge rounds on its own: 10.4 to 10 and 110.6 to 111 across, 20.6 to 21
 * and 120.8 to 121 down. A 101x100 viewport, a 100x100 field, the odd column
 * in the right bar.
 */
RB_TEST(camera2d, viewport_edges_round_to_whole_pixels) {
    rb_camera2d camera = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){1.0f, 1.0f});
    camera.viewport = (rb_rect){10.4f, 20.6f, 100.2f, 100.2f};
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1600, 900), 10, 21, 100, 100);
}

/* Partly off the window, larger than it: the field goes where the viewport says. */
RB_TEST(camera2d, viewport_may_reach_past_the_window) {
    rb_camera2d camera = blink_camera();
    camera.viewport = (rb_rect){-320.0f, -180.0f, 3200.0f, 1800.0f};
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1600, 900), -320, -180, 3200, 1800);
}

RB_TEST(camera2d, viewport_without_area_is_the_whole_window) {
    rb_camera2d camera = blink_camera();
    camera.viewport = (rb_rect){100.0f, 50.0f, 0.0f, 360.0f};
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1280, 720), 0, 0, 1280, 720);
    camera.viewport = (rb_rect){100.0f, 50.0f, -640.0f, 360.0f};
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1280, 720), 0, 0, 1280, 720);
    camera.viewport = (rb_rect){NAN, 50.0f, 640.0f, 360.0f};
    EXPECT_FIELD(rb_camera2d_field_rect(&camera, 1280, 720), 0, 0, 1280, 720);
}

/* So far off that a cast to i32 would overflow: clamped, the field is far away, not garbage. */
RB_TEST(camera2d, viewport_far_away_stays_defined) {
    rb_camera2d camera = blink_camera();
    camera.viewport = (rb_rect){-1e30f, 0.0f, 640.0f, 360.0f};
    rb_camera2d_field field = rb_camera2d_field_rect(&camera, 1600, 900);
    RB_EXPECT(field.x <= -16777216);
}

/* A viewport too thin to keep a pixel: an empty field, a finite view. */
RB_TEST(camera2d, viewport_rounded_to_nothing_gives_an_empty_field) {
    rb_camera2d camera = blink_camera();
    camera.viewport = (rb_rect){10.0f, 10.0f, 0.2f, 360.0f};
    rb_camera2d_field field = rb_camera2d_field_rect(&camera, 1600, 900);
    RB_EXPECT_EQ_UINT(field.width, 0u);
    rb_mat4 m = rb_camera2d_projection(&camera, 1600, 900);
    rb_vec2 p = transform(m, (rb_vec2){8.0f, 4.5f});
    RB_EXPECT(isfinite(p.x) && isfinite(p.y));
}

/*
 * The view covers the whole 1600x900 window, the field at (100, 50), 640x360:
 * its corners land on those pixels in normalized coordinates (x 2/1600 per
 * pixel, from -1).
 */
RB_TEST(camera2d, projection_puts_the_area_shown_on_the_viewport) {
    rb_camera2d camera = blink_camera();
    camera.viewport = (rb_rect){100.0f, 50.0f, 640.0f, 360.0f};
    rb_mat4 m = rb_camera2d_projection(&camera, 1600, 900);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){0.0f, 0.0f}), -1.0f + 100.0f / 800.0f,
                     -1.0f + 50.0f / 450.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){16.0f, 9.0f}), -1.0f + 740.0f / 800.0f,
                     -1.0f + 410.0f / 450.0f);
}

/* Bars on the whole window: the field's top row is 152 pixels down, not at -1. */
RB_TEST(camera2d, projection_leaves_the_bars_outside_the_area) {
    rb_camera2d camera = blink_camera();
    rb_mat4     m = rb_camera2d_projection(&camera, 1280, 1024);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){0.0f, 0.0f}), -1.0f, -1.0f + 152.0f / 512.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){16.0f, 9.0f}), 1.0f, -1.0f + 872.0f / 512.0f);
}

/* The mouse through a viewport: its top-left pixel is the area's corner, 40 pixels per unit. */
RB_TEST(camera2d, screen_to_world_follows_the_viewport) {
    rb_camera2d camera = blink_camera();
    camera.viewport = (rb_rect){100.0f, 50.0f, 640.0f, 360.0f};
    rb_vec2 target = {1600.0f, 900.0f};
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&camera, target, (rb_vec2){100.0f, 50.0f}), 0.0f,
                     0.0f);
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&camera, target, (rb_vec2){420.0f, 230.0f}), 8.0f,
                     4.5f);
    /* Left of the viewport: outside the area shown. */
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&camera, target, (rb_vec2){60.0f, 50.0f}), -1.0f,
                     0.0f);
    rb_vec2 point = {3.25f, 7.75f};
    rb_vec2 back = rb_camera2d_screen_to_world(&camera, target,
                                               rb_camera2d_world_to_screen(&camera, target, point));
    EXPECT_VEC2_NEAR(back, point.x, point.y);
}

/* ============================================================================
 * Fit
 * ========================================================================== */

/* A camera as large as the window: its zoom is pixels per unit. */
static rb_camera2d window_camera(f32 width, f32 height) {
    return rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){width, height});
}

/* 640x360 in 1600x900: 2.5 pixels a unit fit, whole pixels round it to 2. */
RB_TEST(camera2d, fit_centers_and_zooms_on_the_rectangle) {
    rb_camera2d camera = window_camera(1600.0f, 900.0f);
    rb_camera2d exact = rb_camera2d_fit(&camera, (rb_vec2){1600.0f, 900.0f},
                                        &(rb_camera2d_fit_desc){.rect = {704, 0, 640, 360}});
    EXPECT_VEC2_NEAR(exact.center, 1024.0f, 180.0f);
    RB_EXPECT_NEAR(exact.zoom, 2.5f, 1e-5f);
    rb_camera2d whole =
        rb_camera2d_fit(&camera, (rb_vec2){1600.0f, 900.0f},
                        &(rb_camera2d_fit_desc){.rect = {704, 0, 640, 360}, .whole_pixels = true});
    RB_EXPECT_NEAR(whole.zoom, 2.0f, 1e-5f);
    EXPECT_VEC2_NEAR(whole.size, 1600.0f, 900.0f);
}

/* An exact multiple stays: 1280 / 640 is 2, not 1 from a float a hair below it. */
RB_TEST(camera2d, fit_keeps_an_exact_whole_zoom) {
    rb_camera2d camera = window_camera(1280.0f, 720.0f);
    rb_camera2d fit =
        rb_camera2d_fit(&camera, (rb_vec2){1280.0f, 720.0f},
                        &(rb_camera2d_fit_desc){.rect = {0, 0, 640, 360}, .whole_pixels = true});
    RB_EXPECT_NEAR(fit.zoom, 2.0f, 1e-5f);
}

/*
 * Blink's camera, 80 pixels a unit at zoom 1 in 1280x720. A 7x7 square fits
 * at 720 / 7 = 102.86 pixels a unit; whole, 102: zoom 102 / 80.
 */
RB_TEST(camera2d, fit_rounds_pixels_per_unit_for_any_camera) {
    rb_camera2d camera = blink_camera();
    rb_camera2d fit =
        rb_camera2d_fit(&camera, (rb_vec2){1280.0f, 720.0f},
                        &(rb_camera2d_fit_desc){.rect = {1, 1, 7, 7}, .whole_pixels = true});
    RB_EXPECT_NEAR(fit.zoom, 102.0f / 80.0f, 1e-5f);
}

/*
 * 16x9 in 1366x768: 85.33 pixels a unit, a field 1365.33 wide rounded to 1365. The rounding must
 * not reach the scale: whole on both axes, and a square stays a square.
 */
RB_TEST(camera2d, fit_is_whole_on_both_axes_where_the_field_rounds) {
    rb_camera2d camera = blink_camera();
    rb_vec2     target = {1366.0f, 768.0f};
    rb_camera2d fit = rb_camera2d_fit(
        &camera, target, &(rb_camera2d_fit_desc){.rect = {0, 0, 16, 9}, .whole_pixels = true});
    rb_vec2 from = rb_camera2d_world_to_screen(&fit, target, (rb_vec2){3.0f, 2.0f});
    rb_vec2 to = rb_camera2d_world_to_screen(&fit, target, (rb_vec2){13.0f, 7.0f});
    RB_EXPECT_NEAR(to.x - from.x, 850.0f, 1e-3f);
    RB_EXPECT_NEAR(to.y - from.y, 425.0f, 1e-3f);
}

/* Less than a pixel a unit: whole pixels cannot hold, the fraction stays. */
RB_TEST(camera2d, fit_below_one_pixel_a_unit_keeps_the_fraction) {
    rb_camera2d camera = window_camera(1280.0f, 720.0f);
    rb_camera2d fit =
        rb_camera2d_fit(&camera, (rb_vec2){1280.0f, 720.0f},
                        &(rb_camera2d_fit_desc){.rect = {0, 0, 2560, 1440}, .whole_pixels = true});
    RB_EXPECT_NEAR(fit.zoom, 0.5f, 1e-5f);
}

/* 20 pixels kept on each side: 1240 of 1280 across, 680 of 720 down for a 16:9 area. */
RB_TEST(camera2d, fit_leaves_the_margin_free) {
    rb_camera2d camera = window_camera(1280.0f, 720.0f);
    rb_camera2d fit =
        rb_camera2d_fit(&camera, (rb_vec2){1280.0f, 720.0f},
                        &(rb_camera2d_fit_desc){.rect = {0, 0, 1600, 900}, .margin = 20.0f});
    RB_EXPECT_NEAR(fit.zoom, 680.0f / 900.0f, 1e-5f);
}

/*
 * Through a 320x180 viewport, a quarter of the window: 0.25 pixels a unit at
 * zoom 1, so 160x90 units fill it at zoom 8, their corner on the viewport's.
 */
RB_TEST(camera2d, fit_follows_the_viewport) {
    rb_camera2d camera = window_camera(1280.0f, 720.0f);
    camera.viewport = (rb_rect){16.0f, 16.0f, 320.0f, 180.0f};
    rb_camera2d fit = rb_camera2d_fit(&camera, (rb_vec2){1280.0f, 720.0f},
                                      &(rb_camera2d_fit_desc){.rect = {0, 0, 160, 90}});
    RB_EXPECT_NEAR(fit.zoom, 8.0f, 1e-5f);
    rb_vec2 corner = rb_camera2d_world_to_screen(&fit, (rb_vec2){1280.0f, 720.0f}, (rb_vec2){0, 0});
    EXPECT_VEC2_NEAR(corner, 16.0f, 16.0f);
}

/* Nothing to fit, or no window: only the center moves. */
RB_TEST(camera2d, fit_without_area_only_moves_the_center) {
    rb_camera2d camera = window_camera(1280.0f, 720.0f);
    camera.zoom = 3.0f;
    rb_camera2d fit = rb_camera2d_fit(&camera, (rb_vec2){1280.0f, 720.0f},
                                      &(rb_camera2d_fit_desc){.rect = {10, 20, 0, 0}});
    EXPECT_VEC2_NEAR(fit.center, 10.0f, 20.0f);
    RB_EXPECT_NEAR(fit.zoom, 3.0f, 1e-7f);
    fit = rb_camera2d_fit(&camera, (rb_vec2){0.0f, 0.0f},
                          &(rb_camera2d_fit_desc){.rect = {0, 0, 640, 360}});
    RB_EXPECT_NEAR(fit.zoom, 3.0f, 1e-7f);
    fit = rb_camera2d_fit(&camera, (rb_vec2){1280.0f, 720.0f},
                          &(rb_camera2d_fit_desc){.rect = {0, 0, 640, 360}, .margin = 400.0f});
    RB_EXPECT_NEAR(fit.zoom, 3.0f, 1e-7f);
}

/* ============================================================================
 * Zoom at a point
 * ========================================================================== */

/* Center 0, the cursor 100 pixels right of it at zoom 1: zoom 2 moves the center to 50. */
RB_TEST(camera2d, zoom_at_keeps_the_point_under_the_cursor) {
    rb_camera2d camera = window_camera(1280.0f, 720.0f);
    rb_vec2     target = {1280.0f, 720.0f};
    rb_vec2     cursor = {740.0f, 360.0f};
    rb_camera2d zoomed = rb_camera2d_zoom_at(&camera, target, cursor, 2.0f);
    EXPECT_VEC2_NEAR(zoomed.center, 50.0f, 0.0f);
    RB_EXPECT_NEAR(zoomed.zoom, 2.0f, 1e-7f);
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&zoomed, target, cursor), 100.0f, 0.0f);
}

/* Any camera, viewport and point: what was under the cursor still is. */
RB_TEST(camera2d, zoom_at_holds_through_a_viewport) {
    rb_camera2d camera = blink_camera();
    camera.viewport = (rb_rect){100.0f, 50.0f, 640.0f, 360.0f};
    camera.zoom = 1.5f;
    rb_vec2     target = {1600.0f, 900.0f};
    rb_vec2     cursor = {213.0f, 377.0f};
    rb_vec2     before = rb_camera2d_screen_to_world(&camera, target, cursor);
    rb_camera2d zoomed = rb_camera2d_zoom_at(&camera, target, cursor, 0.4f);
    EXPECT_VEC2_NEAR(rb_camera2d_screen_to_world(&zoomed, target, cursor), before.x, before.y);
}

/* ============================================================================
 * Blend
 * ========================================================================== */

/* From zoom 0.5 to 2: 1 halfway (twice each half), the center halfway in a line. */
RB_TEST(camera2d, blend_moves_the_zoom_by_a_steady_factor) {
    rb_camera2d a = window_camera(1280.0f, 720.0f);
    rb_camera2d b = a;
    a.zoom = 0.5f;
    b.zoom = 2.0f;
    b.center = (rb_vec2){100.0f, -40.0f};
    rb_camera2d half = rb_camera2d_blend(&a, &b, 0.5f);
    RB_EXPECT_NEAR(half.zoom, 1.0f, 1e-5f);
    EXPECT_VEC2_NEAR(half.center, 50.0f, -20.0f);
    RB_EXPECT_NEAR(rb_camera2d_blend(&a, &b, 0.0f).zoom, 0.5f, 1e-6f);
    RB_EXPECT_NEAR(rb_camera2d_blend(&a, &b, 1.0f).zoom, 2.0f, 1e-5f);
}

RB_TEST(camera2d, blend_moves_size_and_viewport_in_a_line) {
    rb_camera2d a = blink_camera();
    rb_camera2d b = blink_camera();
    b.size = (rb_vec2){32.0f, 18.0f};
    b.viewport = (rb_rect){100.0f, 0.0f, 640.0f, 360.0f};
    rb_camera2d quarter = rb_camera2d_blend(&a, &b, 0.25f);
    EXPECT_VEC2_NEAR(quarter.size, 20.0f, 11.25f);
    RB_EXPECT_NEAR(quarter.viewport.x, 25.0f, 1e-5f);
    RB_EXPECT_NEAR(quarter.viewport.width, 160.0f, 1e-5f);
}

/* ============================================================================
 * Bounds
 * ========================================================================== */

/* Seedling's garden, 768x512 units, and a camera that shows 320x180 of them in 1280x720. */
static const rb_rect GARDEN = {0.0f, 0.0f, 768.0f, 512.0f};
static const rb_vec2 GARDEN_WINDOW = {1280.0f, 720.0f};

static rb_vec2 kept_inside(rb_vec2 center, rb_rect bounds) {
    rb_camera2d camera = rb_camera2d_make(center, (rb_vec2){320.0f, 180.0f});
    return rb_camera2d_keep_inside(&camera, GARDEN_WINDOW, bounds).center;
}

RB_TEST(camera2d, keep_inside_stops_at_each_edge) {
    EXPECT_VEC2_NEAR(kept_inside((rb_vec2){100.0f, 200.0f}, GARDEN), 160.0f, 200.0f);
    EXPECT_VEC2_NEAR(kept_inside((rb_vec2){700.0f, 200.0f}, GARDEN), 608.0f, 200.0f);
    EXPECT_VEC2_NEAR(kept_inside((rb_vec2){300.0f, -50.0f}, GARDEN), 300.0f, 90.0f);
    EXPECT_VEC2_NEAR(kept_inside((rb_vec2){300.0f, 500.0f}, GARDEN), 300.0f, 422.0f);
}

RB_TEST(camera2d, keep_inside_leaves_a_camera_that_is_inside) {
    rb_camera2d camera = rb_camera2d_make((rb_vec2){300.25f, 200.5f}, (rb_vec2){320.0f, 180.0f});
    camera.viewport = (rb_rect){0.0f, 0.0f, 640.0f, 360.0f};
    rb_camera2d kept = rb_camera2d_keep_inside(&camera, GARDEN_WINDOW, GARDEN);
    RB_EXPECT_NEAR(kept.center.x, 300.25f, 0.0f);
    RB_EXPECT_NEAR(kept.center.y, 200.5f, 0.0f);
    EXPECT_VEC2_NEAR(kept.size, 320.0f, 180.0f);
    RB_EXPECT_NEAR(kept.zoom, 1.0f, 0.0f);
    RB_EXPECT_NEAR(kept.viewport.width, 640.0f, 0.0f);
}

/* A room narrower than the view, not at the origin: centered across, free along the other axis. */
RB_TEST(camera2d, keep_inside_centers_what_is_smaller_than_the_view) {
    rb_rect room = {50.0f, 0.0f, 200.0f, 512.0f};
    EXPECT_VEC2_NEAR(kept_inside((rb_vec2){700.0f, 200.0f}, room), 150.0f, 200.0f);
    EXPECT_VEC2_NEAR(kept_inside((rb_vec2){0.0f, 0.0f}, room), 150.0f, 90.0f);
}

/*
 * Bounds wider than the view by the smallest f32: worked out each from its own
 * edge, the two limits of the center would cross at many of these places.
 */
RB_TEST(camera2d, keep_inside_holds_where_bounds_and_view_are_as_wide) {
    rb_camera2d camera = rb_camera2d_make((rb_vec2){0.0f, 90.0f}, (rb_vec2){320.1f, 180.0f});
    f32         shown = rb_camera2d_shown_rect(&camera, GARDEN_WINDOW).width;
    for (u32 i = 0; i < 200; ++i) {
        f32     start = 1000.3f + (f32)i * 0.37f;
        rb_rect bounds = {start, 0.0f, nextafterf(shown, 400.0f), 180.0f};
        rb_vec2 center = rb_camera2d_keep_inside(&camera, GARDEN_WINDOW, bounds).center;
        RB_EXPECT_NEAR(center.x, start + shown * 0.5f, 0.001f);
    }
}

/* Closer, less is shown and the camera goes nearer to the edge. */
RB_TEST(camera2d, keep_inside_follows_the_zoom) {
    rb_camera2d camera = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){320.0f, 180.0f});
    camera.zoom = 2.0f;
    EXPECT_VEC2_NEAR(rb_camera2d_keep_inside(&camera, GARDEN_WINDOW, GARDEN).center, 80.0f, 45.0f);
}

RB_TEST(camera2d, keep_inside_without_an_area_changes_nothing) {
    EXPECT_VEC2_NEAR(kept_inside((rb_vec2){-40.0f, 900.0f}, (rb_rect){0}), -40.0f, 900.0f);
    EXPECT_VEC2_NEAR(kept_inside((rb_vec2){-40.0f, 900.0f}, (rb_rect){0.0f, 0.0f, 768.0f, 0.0f}),
                     -40.0f, 900.0f);
}
