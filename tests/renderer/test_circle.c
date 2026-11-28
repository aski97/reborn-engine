/*
 * Circle geometry (ADR 0029): a circle's defaults resolved into the shape the
 * shader measures. Pure math, no window: runs on every platform.
 */
#include "rb_test.h"

#include <reborn/math.h>
#include <reborn/renderer.h>

#include <math.h>

#include "renderer/circle_internal.h"

/* RB_EXPECT_NEAR compares f64: the casts make the promotion of f32 explicit. */
#define EXPECT_F32_NEAR(a, b, eps) RB_EXPECT_NEAR((f64)(a), (f64)(b), (f64)(eps))

#define EXPECT_VEC2_NEAR(v, ex, ey)                                                                \
    do {                                                                                           \
        EXPECT_F32_NEAR((v).x, (ex), 1e-6f);                                                       \
        EXPECT_F32_NEAR((v).y, (ey), 1e-6f);                                                       \
    } while (0)

/* The whole turn is sent as exactly (-1, 0): the shader compares against it. */
#define EXPECT_WHOLE_TURN(shape)                                                                   \
    do {                                                                                           \
        RB_EXPECT((shape).half_sweep.x == -1.0f);                                                  \
        RB_EXPECT((shape).half_sweep.y == 0.0f);                                                   \
    } while (0)

static rb_circle_shape make(rb_circle circle) {
    rb_circle_shape shape = {0};
    RB_EXPECT(rb_circle_shape_make(&circle, 0.01f, &shape));
    return shape;
}

/* ============================================================================
 * Defaults
 * ========================================================================== */

/* Only a center, a radius and a color: a disc, the whole turn. */
RB_TEST(circle, the_fields_left_out_make_a_disc) {
    rb_circle_shape shape = make((rb_circle){.center = {3.0f, -2.0f}, .radius = 0.5f});
    EXPECT_VEC2_NEAR(shape.center, 3.0f, -2.0f);
    RB_EXPECT(shape.outer == 0.5f);
    RB_EXPECT(shape.inner == 0.0f);
    EXPECT_WHOLE_TURN(shape);
    /* Rotation 0: the middle along +x, exactly. */
    RB_EXPECT(shape.middle.x == 1.0f);
    RB_EXPECT(shape.middle.y == 0.0f);
}

/* The square drawn reaches a pixel past the radius, for the edge's fading half pixel. */
RB_TEST(circle, the_square_reaches_a_pixel_past_the_radius) {
    rb_circle       circle = {.radius = 2.0f};
    rb_circle_shape shape;
    RB_REQUIRE(rb_circle_shape_make(&circle, 0.01f, &shape));
    EXPECT_F32_NEAR(shape.extent, 2.01f, 1e-6f);
    RB_REQUIRE(rb_circle_shape_make(&circle, 1.0f, &shape));
    EXPECT_F32_NEAR(shape.extent, 3.0f, 1e-6f);
}

/* ============================================================================
 * Radius and thickness
 * ========================================================================== */

RB_TEST(circle, no_radius_draws_nothing) {
    f32 radii[] = {0.0f, -1.0f, NAN};
    for (usize i = 0; i < sizeof(radii) / sizeof(radii[0]); ++i) {
        rb_circle_shape shape = {.outer = 42.0f};
        RB_EXPECT(!rb_circle_shape_make(&(rb_circle){.radius = radii[i]}, 1.0f, &shape));
        /* Untouched on failure. */
        RB_EXPECT(shape.outer == 42.0f);
    }
}

/* The thickness goes inward from the radius: the ring stays inside it. */
RB_TEST(circle, a_thickness_makes_a_ring_inside_the_radius) {
    rb_circle_shape shape = make((rb_circle){.radius = 2.0f, .thickness = 0.25f});
    RB_EXPECT(shape.outer == 2.0f);
    EXPECT_F32_NEAR(shape.inner, 1.75f, 1e-6f);
}

/* As thick as the radius or more fills it, as does a thickness of 0 or less. */
RB_TEST(circle, a_thickness_out_of_range_fills) {
    f32 thicknesses[] = {2.0f, 5.0f, -0.5f, NAN};
    for (usize i = 0; i < sizeof(thicknesses) / sizeof(thicknesses[0]); ++i) {
        rb_circle_shape shape = make((rb_circle){.radius = 2.0f, .thickness = thicknesses[i]});
        RB_EXPECT(shape.inner == 0.0f);
    }
}

/* ============================================================================
 * Arcs
 * ========================================================================== */

/* A quarter turn of arc: its ends an eighth of a turn each side of the middle. */
RB_TEST(circle, a_sweep_gives_the_direction_of_its_end) {
    rb_circle_shape shape = make((rb_circle){.radius = 1.0f, .sweep = RB_PI * 0.5f});
    EXPECT_VEC2_NEAR(shape.half_sweep, cosf(RB_PI * 0.25f), sinf(RB_PI * 0.25f));
}

/* Symmetric about its middle: the sign of the sweep changes nothing. */
RB_TEST(circle, a_negative_sweep_is_the_same_arc) {
    rb_circle_shape positive = make((rb_circle){.radius = 1.0f, .sweep = 1.2f});
    rb_circle_shape negative = make((rb_circle){.radius = 1.0f, .sweep = -1.2f});
    RB_EXPECT(positive.half_sweep.x == negative.half_sweep.x);
    RB_EXPECT(positive.half_sweep.y == negative.half_sweep.y);
}

/* 0, a whole turn, more, or not a number: the whole circle, without ends. */
RB_TEST(circle, a_sweep_out_of_range_is_the_whole_circle) {
    f32 sweeps[] = {0.0f, 2.0f * RB_PI, 10.0f, -7.0f, NAN, INFINITY};
    for (usize i = 0; i < sizeof(sweeps) / sizeof(sweeps[0]); ++i) {
        rb_circle_shape shape = make((rb_circle){.radius = 1.0f, .sweep = sweeps[i]});
        EXPECT_WHOLE_TURN(shape);
    }
}

/*
 * Just under a whole turn is still an arc, with a gap at the back: half its
 * sweep is just under half a turn, its end's direction just above (-1, 0).
 */
RB_TEST(circle, just_under_a_whole_turn_keeps_a_gap) {
    rb_circle_shape shape = make((rb_circle){.radius = 1.0f, .sweep = 2.0f * RB_PI - 0.1f});
    RB_EXPECT(shape.half_sweep.x > -1.0f);
    RB_EXPECT(shape.half_sweep.y > 0.0f);
}

/* A quarter turn clockwise: the middle points down the screen (y down, ADR 0026). */
RB_TEST(circle, the_rotation_points_the_middle_clockwise) {
    rb_circle_shape shape =
        make((rb_circle){.radius = 1.0f, .rotation = RB_PI * 0.5f, .sweep = 1.0f});
    EXPECT_VEC2_NEAR(shape.middle, 0.0f, 1.0f);
}
