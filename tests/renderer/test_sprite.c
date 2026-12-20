/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sprite geometry: the quad turned about its center as a corner and two edges, the region a sprite
 * shows, its rounded corners and border. Pure math, no window.
 */
#include "rb_test.h"

#include <reborn/core/math.h>
#include <reborn/renderer/renderer.h>

#include <math.h>

#include "renderer/sprite_internal.h"

#define EXPECT_VEC2_NEAR(v, ex, ey) RB_EXPECT_VEC2_NEAR(v, ex, ey, 1e-5)

/* Bit for bit: upright, a sprite is exactly the rectangle given. */
#define EXPECT_VEC2_EXACT(v, ex, ey)                                                               \
    do {                                                                                           \
        RB_EXPECT((v).x == (ex));                                                                  \
        RB_EXPECT((v).y == (ey));                                                                  \
    } while (0)

static rb_vec2 quad_center(rb_sprite_quad quad) {
    return rb_vec2_add(quad.origin, rb_vec2_scale(rb_vec2_add(quad.axis_x, quad.axis_y), 0.5f));
}

/* ============================================================================
 * Geometry
 * ========================================================================== */

/* Fractions that do not survive (x + w/2) - w/2: the corner must still come back exact. */
RB_TEST(sprite, upright_keeps_the_rectangle_exactly) {
    rb_rect        rect = {0.1f, 0.7f, 3.3f, 0.3f};
    rb_sprite_quad quad = rb_sprite_quad_make(rect, 0.0f);
    EXPECT_VEC2_EXACT(quad.origin, 0.1f, 0.7f);
    EXPECT_VEC2_EXACT(quad.axis_x, 3.3f, 0.0f);
    EXPECT_VEC2_EXACT(quad.axis_y, 0.0f, 0.3f);
}

/*
 * A 2 x 0.5 segment with its center at (5, 3), turned a quarter: it stands
 * up, x 4.75..5.25, y 2..4. Its top-left corner goes to the top right: with y
 * down, a positive angle turns clockwise.
 */
RB_TEST(sprite, a_quarter_turn_stands_the_quad_up_clockwise) {
    rb_sprite_quad quad = rb_sprite_quad_make((rb_rect){4.0f, 2.75f, 2.0f, 0.5f}, RB_PI * 0.5f);
    EXPECT_VEC2_NEAR(quad.origin, 5.25f, 2.0f);
    EXPECT_VEC2_NEAR(quad.axis_x, 0.0f, 2.0f);
    EXPECT_VEC2_NEAR(quad.axis_y, -0.5f, 0.0f);
    /* The other three corners. */
    EXPECT_VEC2_NEAR(rb_vec2_add(quad.origin, quad.axis_x), 5.25f, 4.0f);
    EXPECT_VEC2_NEAR(rb_vec2_add(quad.origin, quad.axis_y), 4.75f, 2.0f);
    EXPECT_VEC2_NEAR(rb_vec2_add(rb_vec2_add(quad.origin, quad.axis_x), quad.axis_y), 4.75f, 4.0f);
}

/* A small positive angle tips the top edge's right end down the screen (y grows). */
RB_TEST(sprite, a_positive_angle_turns_clockwise_on_screen) {
    rb_sprite_quad quad = rb_sprite_quad_make((rb_rect){0.0f, 0.0f, 10.0f, 2.0f}, 0.1f);
    RB_EXPECT(quad.axis_x.y > 0.0f);
    RB_EXPECT(quad.axis_y.x < 0.0f);
}

/* Turning moves no quad: its center, edge lengths and right angle stay at any angle. */
RB_TEST(sprite, the_quad_turns_in_place_and_keeps_its_shape) {
    rb_rect rect = {-3.0f, 8.0f, 6.0f, 1.5f};
    f32     angles[] = {0.3f, -0.3f, 1.0f, RB_PI, -2.5f, 100.0f};
    for (usize i = 0; i < sizeof(angles) / sizeof(angles[0]); ++i) {
        rb_sprite_quad quad = rb_sprite_quad_make(rect, angles[i]);
        EXPECT_VEC2_NEAR(quad_center(quad), 0.0f, 8.75f);
        RB_EXPECT_NEAR(rb_vec2_length(quad.axis_x), 6.0f, 1e-5f);
        RB_EXPECT_NEAR(rb_vec2_length(quad.axis_y), 1.5f, 1e-5f);
        RB_EXPECT_NEAR(rb_vec2_dot(quad.axis_x, quad.axis_y), 0.0f, 1e-5f);
    }
}

/* The CPU's sine and cosine: a whole turn, even several, comes back upright. */
RB_TEST(sprite, whole_turns_come_back_upright) {
    rb_rect rect = {1.0f, 2.0f, 4.0f, 3.0f};
    f32     turns[] = {2.0f * RB_PI, -2.0f * RB_PI, 20.0f * RB_PI};
    for (usize i = 0; i < sizeof(turns) / sizeof(turns[0]); ++i) {
        rb_sprite_quad quad = rb_sprite_quad_make(rect, turns[i]);
        /*
         * 20 pi as a float is off by a few millionths of a radian (its spacing
         * near 63 is 4e-6): upright within that, times the quad's size.
         */
        RB_EXPECT_NEAR(quad.origin.x, 1.0f, 1e-4f);
        RB_EXPECT_NEAR(quad.origin.y, 2.0f, 1e-4f);
        RB_EXPECT_NEAR(quad.axis_x.x, 4.0f, 1e-4f);
        RB_EXPECT_NEAR(quad.axis_x.y, 0.0f, 1e-4f);
        RB_EXPECT_NEAR(quad.axis_y.x, 0.0f, 1e-4f);
        RB_EXPECT_NEAR(quad.axis_y.y, 3.0f, 1e-4f);
    }
}

/* Same center and edges as the turned rectangle; matches rb_vec2_rotate on each edge. */
RB_TEST(sprite, the_edges_turn_like_vectors) {
    f32            angle = 0.8f;
    rb_sprite_quad quad = rb_sprite_quad_make((rb_rect){0.0f, 0.0f, 3.0f, 2.0f}, angle);
    rb_vec2        x = rb_vec2_rotate((rb_vec2){3.0f, 0.0f}, angle);
    rb_vec2        y = rb_vec2_rotate((rb_vec2){0.0f, 2.0f}, angle);
    EXPECT_VEC2_NEAR(quad.axis_x, x.x, x.y);
    EXPECT_VEC2_NEAR(quad.axis_y, y.x, y.y);
}

/* A negative size (mirrored, as a texture region can be) turns about the same center. */
RB_TEST(sprite, a_negative_size_turns_about_its_center) {
    rb_rect        rect = {10.0f, 10.0f, -4.0f, 2.0f}; /* spans x 6..10 */
    rb_sprite_quad upright = rb_sprite_quad_make(rect, 0.0f);
    EXPECT_VEC2_EXACT(upright.origin, 10.0f, 10.0f);
    EXPECT_VEC2_EXACT(upright.axis_x, -4.0f, 0.0f);
    rb_sprite_quad turned = rb_sprite_quad_make(rect, 1.2f);
    EXPECT_VEC2_NEAR(quad_center(turned), 8.0f, 11.0f);
}

RB_TEST(sprite, centered_it_is_half_its_size_on_each_side) {
    rb_sprite sprite = {.rect = {10.0f, 20.0f, 5.0f, 2.0f}};
    RB_EXPECT_RECT_NEAR(rb_sprite_rect(&sprite), 10.0f, 20.0f, 5.0f, 2.0f, 0.0f);
    sprite.centered = true;
    RB_EXPECT_RECT_NEAR(rb_sprite_rect(&sprite), 7.5f, 19.0f, 5.0f, 2.0f, 0.0f);
    /* Turned, it stays on the same point. */
    EXPECT_VEC2_NEAR(quad_center(rb_sprite_quad_make(rb_sprite_rect(&sprite), 0.7f)), 10.0f, 20.0f);
    /* A negative size still goes the other way, about the same center. */
    sprite.rect.width = -5.0f;
    RB_EXPECT_RECT_NEAR(rb_sprite_rect(&sprite), 12.5f, 19.0f, -5.0f, 2.0f, 0.0f);
}

/* ============================================================================
 * Region
 * ========================================================================== */

RB_TEST(sprite, a_source_left_out_is_the_whole_texture) {
    rb_rect whole = rb_sprite_source(&(rb_sprite){0}, 64, 32);
    EXPECT_VEC2_EXACT(((rb_vec2){whole.x, whole.y}), 0.0f, 0.0f);
    EXPECT_VEC2_EXACT(((rb_vec2){whole.width, whole.height}), 64.0f, 32.0f);
    /* Only the size matters: a position without a size is still "left out". */
    rb_rect moved = rb_sprite_source(&(rb_sprite){.source = {5.0f, 6.0f, 0.0f, 0.0f}}, 64, 32);
    EXPECT_VEC2_EXACT(((rb_vec2){moved.width, moved.height}), 64.0f, 32.0f);
}

RB_TEST(sprite, a_source_with_a_size_is_kept) {
    rb_rect regions[] = {
        {16.0f, 8.0f, 8.0f, 8.0f},  /* a glyph */
        {2.0f, 0.0f, -2.0f, 2.0f},  /* mirrored */
        {0.0f, 0.0f, 0.0f, 4.0f},   /* no width, but a height: as given */
        {1.5f, 1.5f, 0.25f, 0.25f}, /* fractions */
    };
    for (usize i = 0; i < sizeof(regions) / sizeof(regions[0]); ++i) {
        rb_rect kept = rb_sprite_source(&(rb_sprite){.source = regions[i]}, 64, 32);
        EXPECT_VEC2_EXACT(((rb_vec2){kept.x, kept.y}), regions[i].x, regions[i].y);
        EXPECT_VEC2_EXACT(((rb_vec2){kept.width, kept.height}), regions[i].width,
                          regions[i].height);
    }
}

RB_TEST(sprite, a_flip_reads_the_region_from_its_other_side) {
    rb_sprite sprite = {.source = {16.0f, 8.0f, 4.0f, 2.0f}, .flip_x = true};
    RB_EXPECT_RECT_NEAR(rb_sprite_source(&sprite, 64, 32), 20.0f, 8.0f, -4.0f, 2.0f, 0.0f);
    sprite.flip_y = true;
    RB_EXPECT_RECT_NEAR(rb_sprite_source(&sprite, 64, 32), 20.0f, 10.0f, -4.0f, -2.0f, 0.0f);
    sprite.flip_x = false;
    RB_EXPECT_RECT_NEAR(rb_sprite_source(&sprite, 64, 32), 16.0f, 10.0f, 4.0f, -2.0f, 0.0f);
    /* The whole texture, with no region given. */
    sprite = (rb_sprite){.flip_x = true};
    RB_EXPECT_RECT_NEAR(rb_sprite_source(&sprite, 64, 32), 64.0f, 0.0f, -64.0f, 32.0f, 0.0f);
    /* A region already mirrored goes back to how it is. */
    sprite.source = (rb_rect){20.0f, 8.0f, -4.0f, 2.0f};
    RB_EXPECT_RECT_NEAR(rb_sprite_source(&sprite, 64, 32), 16.0f, 8.0f, 4.0f, 2.0f, 0.0f);
}

/* ============================================================================
 * Rounded corners and border
 * ========================================================================== */

static const rb_rect  WIDE = {10.0f, 20.0f, 100.0f, 20.0f};
static const rb_color BLUE = {0.0f, 0.0f, 1.0f, 0.5f};

/* Left out, 0, negative or not a number: a plain quad, through the plain shader. */
RB_TEST(sprite, without_corners_or_border_it_has_no_edges) {
    f32 none[] = {0.0f, -3.0f, NAN};
    for (usize i = 0; i < sizeof(none) / sizeof(none[0]); ++i) {
        rb_sprite_edges edges = {.corner_radius = 42.0f};
        RB_EXPECT(!rb_sprite_edges_make(&(rb_sprite){.rect = WIDE,
                                                     .corner_radius = none[i],
                                                     .border_width = none[i],
                                                     .border_color = BLUE},
                                        &edges));
        /* Untouched. */
        RB_EXPECT(edges.corner_radius == 42.0f);
    }
}

RB_TEST(sprite, corners_and_border_are_kept_as_given) {
    rb_sprite_edges edges;
    RB_REQUIRE(rb_sprite_edges_make(
        &(rb_sprite){
            .rect = WIDE, .corner_radius = 4.0f, .border_width = 2.0f, .border_color = BLUE},
        &edges));
    EXPECT_VEC2_EXACT(edges.size, 100.0f, 20.0f);
    RB_EXPECT(edges.corner_radius == 4.0f);
    RB_EXPECT(edges.border_width == 2.0f);
    RB_EXPECT(edges.border_color.b == 1.0f && edges.border_color.a == 0.5f);
}

/* Larger than half the shorter side there is no room for four corners: round ends. */
RB_TEST(sprite, a_corner_radius_stops_at_half_the_shorter_side) {
    f32 radii[] = {10.0f, 11.0f, 1000.0f, INFINITY};
    for (usize i = 0; i < sizeof(radii) / sizeof(radii[0]); ++i) {
        rb_sprite_edges edges;
        RB_REQUIRE(
            rb_sprite_edges_make(&(rb_sprite){.rect = WIDE, .corner_radius = radii[i]}, &edges));
        RB_EXPECT(edges.corner_radius == 10.0f);
    }
}

/* A border color given without a width must not tint the corners' fading edge. */
RB_TEST(sprite, a_border_without_a_width_has_no_color) {
    rb_sprite_edges edges;
    RB_REQUIRE(rb_sprite_edges_make(
        &(rb_sprite){
            .rect = WIDE, .corner_radius = 4.0f, .border_width = -1.0f, .border_color = BLUE},
        &edges));
    RB_EXPECT(edges.border_width == 0.0f);
    RB_EXPECT(edges.border_color.a == 0.0f);
}

/* A negative size mirrors the texture; the shape measured is the same. */
RB_TEST(sprite, a_mirrored_sprite_has_the_same_edges) {
    rb_sprite_edges edges;
    RB_REQUIRE(rb_sprite_edges_make(
        &(rb_sprite){.rect = {110.0f, 20.0f, -100.0f, 20.0f}, .corner_radius = 50.0f}, &edges));
    EXPECT_VEC2_EXACT(edges.size, 100.0f, 20.0f);
    RB_EXPECT(edges.corner_radius == 10.0f);
}

/* The shader divides by the size: without an area the sprite goes the plain way. */
RB_TEST(sprite, a_sprite_with_no_area_has_no_edges) {
    rb_rect empty[] = {{0}, {0.0f, 0.0f, 5.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 5.0f}};
    for (usize i = 0; i < sizeof(empty) / sizeof(empty[0]); ++i) {
        rb_sprite_edges edges;
        RB_EXPECT(!rb_sprite_edges_make(
            &(rb_sprite){.rect = empty[i], .corner_radius = 1.0f, .border_width = 1.0f}, &edges));
    }
}
