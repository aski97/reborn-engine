/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Math: clamping, vectors, bounces, angles, blending, matrices, rectangles. */
#include "rb_test.h"

#include <reborn/core/math.h>

#define EXPECT_VEC2_NEAR(v, ex, ey) RB_EXPECT_VEC2_NEAR(v, ex, ey, 1e-6)

/* What the vertex shader computes: matrix times (x, y, 0, 1), column-major. */
static rb_vec2 transform(rb_mat4 m, rb_vec2 p) {
    return (rb_vec2){
        m.m[0] * p.x + m.m[4] * p.y + m.m[12],
        m.m[1] * p.x + m.m[5] * p.y + m.m[13],
    };
}

/* ============================================================================
 * Numbers
 * ========================================================================== */

RB_TEST(math, clamp_keeps_a_value_within_its_range) {
    RB_EXPECT_NEAR(rb_clamp(0.4f, 0.0f, 1.0f), 0.4f, 0.0f);
    RB_EXPECT_NEAR(rb_clamp(-0.3f, 0.0f, 1.0f), 0.0f, 0.0f);
    RB_EXPECT_NEAR(rb_clamp(7.0f, 0.0f, 1.0f), 1.0f, 0.0f);
    /* The ends belong to the range. */
    RB_EXPECT_NEAR(rb_clamp(0.0f, 0.0f, 1.0f), 0.0f, 0.0f);
    RB_EXPECT_NEAR(rb_clamp(1.0f, 0.0f, 1.0f), 1.0f, 0.0f);
    /* Orbit's arc: a turn of at most 0.131 rad a step, either way. */
    RB_EXPECT_NEAR(rb_clamp(-2.5f, -0.131f, 0.131f), -0.131f, 0.0f);
}

/* A range of one value: a step of 0 seconds lets the arc turn by nothing. */
RB_TEST(math, clamp_to_a_single_value) {
    RB_EXPECT_NEAR(rb_clamp(-2.0f, 0.0f, 0.0f), 0.0f, 0.0f);
    RB_EXPECT_NEAR(rb_clamp(2.0f, 0.0f, 0.0f), 0.0f, 0.0f);
}

/* Not turned into a bound: the bug that made it still shows downstream. */
RB_TEST(math, clamp_keeps_nan) {
    RB_EXPECT(isnan(rb_clamp(NAN, 0.0f, 1.0f)));
}

/* ============================================================================
 * Vectors
 * ========================================================================== */

RB_TEST(math, vec2_add_and_sub_work_per_component) {
    rb_vec2 a = {1.5f, -2.0f};
    rb_vec2 b = {0.5f, 4.0f};
    EXPECT_VEC2_NEAR(rb_vec2_add(a, b), 2.0f, 2.0f);
    EXPECT_VEC2_NEAR(rb_vec2_sub(a, b), 1.0f, -6.0f);
}

RB_TEST(math, vec2_scale_and_mul) {
    EXPECT_VEC2_NEAR(rb_vec2_scale((rb_vec2){3.0f, -1.0f}, 0.5f), 1.5f, -0.5f);
    EXPECT_VEC2_NEAR(rb_vec2_mul((rb_vec2){3.0f, -1.0f}, (rb_vec2){2.0f, 4.0f}), 6.0f, -4.0f);
}

/* By value: nested calls read like the formula, p + v * dt. */
RB_TEST(math, vec2_calls_nest) {
    rb_vec2 p = rb_vec2_add((rb_vec2){1.0f, 1.0f}, rb_vec2_scale((rb_vec2){2.0f, -4.0f}, 0.25f));
    EXPECT_VEC2_NEAR(p, 1.5f, 0.0f);
}

/* ============================================================================
 * Lengths and directions
 * ========================================================================== */

/* The sign says where `a` goes relative to `b`: along, against, or across it. */
RB_TEST(math, dot_sign_tells_toward_away_or_across) {
    rb_vec2 n = {0.0f, 1.0f};
    RB_EXPECT_NEAR(rb_vec2_dot((rb_vec2){2.0f, 3.0f}, n), 3.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_dot((rb_vec2){2.0f, -3.0f}, n), -3.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_dot((rb_vec2){5.0f, 0.0f}, n), 0.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_dot((rb_vec2){2.0f, 1.0f}, (rb_vec2){0.6f, 0.8f}), 2.0f, 1e-6f);
}

RB_TEST(math, length_is_pythagoras) {
    RB_EXPECT_NEAR(rb_vec2_length((rb_vec2){3.0f, 4.0f}), 5.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_length((rb_vec2){-3.0f, -4.0f}), 5.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_length((rb_vec2){0.0f, 0.0f}), 0.0f, 1e-7f);
}

RB_TEST(math, normalize_keeps_the_direction_at_length_one) {
    EXPECT_VEC2_NEAR(rb_vec2_normalize((rb_vec2){3.0f, 4.0f}), 0.6f, 0.8f);
    EXPECT_VEC2_NEAR(rb_vec2_normalize((rb_vec2){0.0f, -7.0f}), 0.0f, -1.0f);
    RB_EXPECT_NEAR(rb_vec2_length(rb_vec2_normalize((rb_vec2){-2.0f, 7.0f})), 1.0f, 1e-6f);
}

/* No direction: zero back, never NaN. */
RB_TEST(math, normalize_leaves_the_zero_vector_zero) {
    rb_vec2 n = rb_vec2_normalize((rb_vec2){0.0f, 0.0f});
    EXPECT_VEC2_NEAR(n, 0.0f, 0.0f);
    /* NaN is the only value that differs from itself. */
    RB_EXPECT(n.x == n.x && n.y == n.y);
}

/* ============================================================================
 * Bounces
 * ========================================================================== */

/*
 * A ball at (11, 8.5) on a ring centered at (8, 4.5) with radius 5: the wall
 * faces (0.6, 0.8) there. Moving at (2, 1), it goes toward the wall (dot 2),
 * comes back at (-0.4, -2.2), as fast as before, going away from it.
 */
RB_TEST(math, reflect_bounces_off_the_ring) {
    rb_vec2 offset = rb_vec2_sub((rb_vec2){11.0f, 8.5f}, (rb_vec2){8.0f, 4.5f});
    RB_EXPECT_NEAR(rb_vec2_length(offset), 5.0f, 1e-6f);
    rb_vec2 n = rb_vec2_normalize(offset);
    rb_vec2 v = {2.0f, 1.0f};
    RB_EXPECT_NEAR(rb_vec2_dot(v, n), 2.0f, 1e-6f);

    rb_vec2 r = rb_vec2_reflect(v, n);
    EXPECT_VEC2_NEAR(r, -0.4f, -2.2f);
    RB_EXPECT_NEAR(rb_vec2_length(r), rb_vec2_length(v), 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_dot(r, n), -2.0f, 1e-6f);
}

/* A floor facing up (y down: -y is up): the vertical part flips, the horizontal stays. */
RB_TEST(math, reflect_flips_only_the_part_along_the_normal) {
    rb_vec2 up = {0.0f, -1.0f};
    EXPECT_VEC2_NEAR(rb_vec2_reflect((rb_vec2){3.0f, 2.0f}, up), 3.0f, -2.0f);
    /* Sliding along the surface: nothing to flip. */
    EXPECT_VEC2_NEAR(rb_vec2_reflect((rb_vec2){3.0f, 0.0f}, up), 3.0f, 0.0f);
}

/* (v . -n)(-n) is (v . n) n: which side the normal faces does not matter. */
RB_TEST(math, reflect_gives_the_same_result_for_either_side) {
    rb_vec2 v = {2.0f, 1.0f};
    rb_vec2 a = rb_vec2_reflect(v, (rb_vec2){0.6f, 0.8f});
    rb_vec2 b = rb_vec2_reflect(v, (rb_vec2){-0.6f, -0.8f});
    EXPECT_VEC2_NEAR(a, b.x, b.y);
}

/* ============================================================================
 * Angles
 * ========================================================================== */

/* Radians from +x; with y down, a quarter turn points below: clockwise on screen. */
RB_TEST(math, from_angle_turns_clockwise_on_screen) {
    EXPECT_VEC2_NEAR(rb_vec2_from_angle(0.0f), 1.0f, 0.0f);
    EXPECT_VEC2_NEAR(rb_vec2_from_angle(RB_PI * 0.5f), 0.0f, 1.0f);
    EXPECT_VEC2_NEAR(rb_vec2_from_angle(RB_PI), -1.0f, 0.0f);
    EXPECT_VEC2_NEAR(rb_vec2_from_angle(RB_PI * 1.5f), 0.0f, -1.0f);
    RB_EXPECT_NEAR(rb_vec2_length(rb_vec2_from_angle(0.7f)), 1.0f, 1e-6f);
}

RB_TEST(math, rotate_turns_about_the_origin_keeping_the_length) {
    EXPECT_VEC2_NEAR(rb_vec2_rotate((rb_vec2){2.0f, 0.0f}, RB_PI * 0.5f), 0.0f, 2.0f);
    EXPECT_VEC2_NEAR(rb_vec2_rotate((rb_vec2){0.0f, 3.0f}, RB_PI), 0.0f, -3.0f);
    rb_vec2 v = {3.0f, 4.0f};
    RB_EXPECT_NEAR(rb_vec2_length(rb_vec2_rotate(v, 1.234f)), 5.0f, 1e-5f);
    /* There and back. */
    rb_vec2 back = rb_vec2_rotate(rb_vec2_rotate(v, 0.8f), -0.8f);
    RB_EXPECT_NEAR(back.x, 3.0f, 1e-5f);
    RB_EXPECT_NEAR(back.y, 4.0f, 1e-5f);
}

/* The two angle functions agree: a direction at a, turned by b, is the one at a + b. */
RB_TEST(math, rotate_agrees_with_from_angle) {
    rb_vec2 turned = rb_vec2_rotate(rb_vec2_from_angle(0.5f), 1.2f);
    rb_vec2 direct = rb_vec2_from_angle(1.7f);
    EXPECT_VEC2_NEAR(turned, direct.x, direct.y);
}

/* atan2 with y down: below the origin is a quarter turn clockwise. */
RB_TEST(math, angle_measures_from_x_clockwise_on_screen) {
    RB_EXPECT_NEAR(rb_vec2_angle((rb_vec2){2.0f, 0.0f}), 0.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_angle((rb_vec2){0.0f, 3.0f}), RB_PI * 0.5f, 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_angle((rb_vec2){0.0f, -3.0f}), -RB_PI * 0.5f, 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_angle((rb_vec2){-1.0f, 0.0f}), RB_PI, 1e-6f);
    RB_EXPECT_NEAR(rb_vec2_angle((rb_vec2){1.0f, 1.0f}), RB_PI * 0.25f, 1e-6f);
}

/* The inverse of from_angle, for any angle already in (-π, π]. */
RB_TEST(math, angle_inverts_from_angle) {
    const f32 angles[] = {-3.0f, -1.2f, 0.0f, 0.4f, 2.9f};
    for (u32 i = 0; i < RB_ARRAY_COUNT(angles); ++i) {
        RB_EXPECT_NEAR(rb_vec2_angle(rb_vec2_from_angle(angles[i])), angles[i], 1e-6f);
        /* The length does not matter. */
        RB_EXPECT_NEAR(rb_vec2_angle(rb_vec2_scale(rb_vec2_from_angle(angles[i]), 7.0f)), angles[i],
                       1e-6f);
    }
}

/* No direction, no NaN: a mouse exactly on a ring's center. */
RB_TEST(math, angle_of_the_zero_vector_is_zero) {
    RB_EXPECT_NEAR(rb_vec2_angle((rb_vec2){0.0f, 0.0f}), 0.0f, 0.0f);
    RB_EXPECT_NEAR(rb_vec2_angle((rb_vec2){-0.0f, 0.0f}), 0.0f, 0.0f);
}

RB_TEST(math, angle_wrap_brings_angles_into_one_turn) {
    RB_EXPECT_NEAR(rb_angle_wrap(RB_PI * 1.5f), -RB_PI * 0.5f, 1e-6f);
    RB_EXPECT_NEAR(rb_angle_wrap(-RB_PI * 1.5f), RB_PI * 0.5f, 1e-6f);
    RB_EXPECT_NEAR(rb_angle_wrap(14.0f * RB_PI + 0.5f), 0.5f, 1e-5f);
    RB_EXPECT_NEAR(rb_angle_wrap(-14.0f * RB_PI - 0.5f), -0.5f, 1e-5f);
    RB_EXPECT_NEAR(rb_angle_wrap(2.0f * RB_PI), 0.0f, 1e-6f);
}

/* Half a turn has two names: the range keeps +π, so a result never flips between them. */
RB_TEST(math, angle_wrap_keeps_plus_pi_and_turns_minus_pi_into_it) {
    RB_EXPECT_NEAR(rb_angle_wrap(RB_PI), RB_PI, 0.0f);
    RB_EXPECT_NEAR(rb_angle_wrap(-RB_PI), RB_PI, 0.0f);
    RB_EXPECT_NEAR(rb_angle_wrap(3.0f * RB_PI), RB_PI, 1e-6f);
}

/* Exactly, not after a round trip through + π - π that would round the last bits. */
RB_TEST(math, angle_wrap_returns_an_angle_in_range_unchanged) {
    const f32 angles[] = {-3.1f, -1e-8f, 0.0f, 1e-8f, 0.1f, 3.1f};
    for (u32 i = 0; i < RB_ARRAY_COUNT(angles); ++i) {
        RB_EXPECT(rb_angle_wrap(angles[i]) == angles[i]);
    }
}

/* Across ±π the shorter turn is small, and its sign says which way. */
RB_TEST(math, angle_wrap_of_a_difference_is_the_shorter_turn) {
    RB_EXPECT_NEAR(rb_angle_wrap(-3.10f - 3.10f), 2.0f * RB_PI - 6.2f, 1e-5f);
    RB_EXPECT_NEAR(rb_angle_wrap(3.10f - -3.10f), 6.2f - 2.0f * RB_PI, 1e-5f);
}

RB_TEST(math, angle_wrap_keeps_nan) {
    RB_EXPECT(isnan(rb_angle_wrap(NAN)));
}

/* ============================================================================
 * Blending
 * ========================================================================== */

RB_TEST(math, lerp_goes_from_a_to_b) {
    RB_EXPECT_NEAR(rb_lerp(2.0f, 6.0f, 0.0f), 2.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_lerp(2.0f, 6.0f, 0.25f), 3.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_lerp(2.0f, 6.0f, 1.0f), 6.0f, 1e-6f);
    /* Beyond the ends, the line goes on. */
    RB_EXPECT_NEAR(rb_lerp(2.0f, 6.0f, 1.5f), 8.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_lerp(2.0f, 6.0f, -0.5f), 0.0f, 1e-6f);
}

/* A quarter of the way across ±π, from either side: never through 0. */
RB_TEST(math, angle_lerp_takes_the_shorter_way) {
    f32 quarter = (2.0f * RB_PI - 6.2f) * 0.25f;
    RB_EXPECT_NEAR(rb_angle_lerp(3.10f, -3.10f, 0.25f), 3.10f + quarter, 1e-5f);
    RB_EXPECT_NEAR(rb_angle_lerp(-3.10f, 3.10f, 0.25f), -3.10f - quarter, 1e-5f);
    /* Away from ±π it is rb_lerp. */
    RB_EXPECT_NEAR(rb_angle_lerp(-0.5f, 1.5f, 0.25f), 0.0f, 1e-6f);
}

/* Past ±π too, where adding the turn alone would give 3.18 in place of -3.10. */
RB_TEST(math, angle_lerp_stays_in_one_turn) {
    RB_EXPECT_NEAR(rb_angle_lerp(3.10f, -3.10f, 0.0f), 3.10f, 0.0f);
    RB_EXPECT_NEAR(rb_angle_lerp(3.10f, -3.10f, 1.0f), -3.10f, 1e-5f);
    /* Two directions given some turns away: 0.5 and 1. */
    RB_EXPECT_NEAR(rb_angle_lerp(4.0f * RB_PI + 0.5f, 1.0f - 2.0f * RB_PI, 0.5f), 0.75f, 1e-5f);
}

/* 3t^2 - 2t^3: slow near the ends, half at half, flat beyond them. */
RB_TEST(math, smoothstep_eases_between_its_edges) {
    RB_EXPECT_NEAR(rb_smoothstep(0.0f, 1.0f, 0.0f), 0.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_smoothstep(0.0f, 1.0f, 0.1f), 0.028f, 1e-6f);
    RB_EXPECT_NEAR(rb_smoothstep(0.0f, 1.0f, 0.5f), 0.5f, 1e-6f);
    RB_EXPECT_NEAR(rb_smoothstep(0.0f, 1.0f, 0.9f), 0.972f, 1e-6f);
    RB_EXPECT_NEAR(rb_smoothstep(0.0f, 1.0f, 1.0f), 1.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_smoothstep(0.0f, 1.0f, -3.0f), 0.0f, 1e-6f);
    RB_EXPECT_NEAR(rb_smoothstep(0.0f, 1.0f, 7.0f), 1.0f, 1e-6f);
}

/* The edges are any range: halfway between 2 and 6 is 4. */
RB_TEST(math, smoothstep_scales_to_its_edges) {
    RB_EXPECT_NEAR(rb_smoothstep(2.0f, 6.0f, 4.0f), 0.5f, 1e-6f);
    RB_EXPECT_NEAR(rb_smoothstep(2.0f, 6.0f, 2.4f), 0.028f, 1e-6f);
    RB_EXPECT(isnan(rb_smoothstep(0.0f, 1.0f, NAN)));
}

/* From 100 to 200 at 8 per second: an eighth of what is left at each step of 1/60 s. */
RB_TEST(math, damp_slows_down_as_it_arrives) {
    f32 value = 100.0f;
    value = rb_damp(value, 200.0f, 8.0f, 1.0f / 60.0f);
    RB_EXPECT_NEAR(value, 112.4827f, 1e-3f);
    value = rb_damp(value, 200.0f, 8.0f, 1.0f / 60.0f);
    RB_EXPECT_NEAR(value, 123.4072f, 1e-3f);
    /* After 1 / rate seconds, 1/e of the way is left. */
    RB_EXPECT_NEAR(rb_damp(100.0f, 200.0f, 8.0f, 0.125f), 200.0f - 100.0f * 0.367879f, 1e-3f);
    RB_EXPECT_NEAR(rb_damp(100.0f, 200.0f, 8.0f, 60.0f), 200.0f, 0.0f);
}

/* A quarter of a second in one call, at 30, at 60 and at 144 per second. */
RB_TEST(math, damp_does_not_depend_on_the_frame_rate) {
    f32       once = rb_damp(-3.0f, 5.0f, 8.0f, 0.25f);
    const u32 calls[] = {8, 15, 36};
    for (u32 i = 0; i < RB_ARRAY_COUNT(calls); ++i) {
        f32 value = -3.0f;
        for (u32 call = 0; call < calls[i]; ++call) {
            value = rb_damp(value, 5.0f, 8.0f, 0.25f / (f32)calls[i]);
        }
        RB_EXPECT_NEAR(value, once, 1e-5f);
    }
}

RB_TEST(math, damp_without_rate_or_time_stands_still) {
    RB_EXPECT_NEAR(rb_damp(3.0f, 9.0f, 0.0f, 1.0f), 3.0f, 0.0f);
    RB_EXPECT_NEAR(rb_damp(3.0f, 9.0f, 8.0f, 0.0f), 3.0f, 0.0f);
}

RB_TEST(math, vec2_damp_works_per_component) {
    rb_vec2 v = rb_vec2_damp((rb_vec2){0.0f, 10.0f}, (rb_vec2){1.0f, 10.0f}, 1.0f, 1.0f);
    EXPECT_VEC2_NEAR(v, 0.632121f, 10.0f);
}

/* A ball drawn 40% of the way between its last two steps. */
RB_TEST(math, vec2_lerp_works_per_component) {
    EXPECT_VEC2_NEAR(rb_vec2_lerp((rb_vec2){1.0f, 5.0f}, (rb_vec2){2.0f, 3.0f}, 0.4f), 1.4f, 4.2f);
    EXPECT_VEC2_NEAR(rb_vec2_lerp((rb_vec2){1.0f, 5.0f}, (rb_vec2){2.0f, 3.0f}, 0.0f), 1.0f, 5.0f);
}

/* ============================================================================
 * Matrices
 * ========================================================================== */

/* Blink's field: 16 x 9 units, (0, 0) at the top left. */
RB_TEST(math, ortho_maps_corners_and_center_to_normalized_coordinates) {
    rb_mat4 m = rb_mat4_ortho(0.0f, 16.0f, 0.0f, 9.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){0.0f, 0.0f}), -1.0f, -1.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){16.0f, 9.0f}), 1.0f, 1.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){8.0f, 4.5f}), 0.0f, 0.0f);
}

/* y down: a larger y goes toward +1, the bottom of the image in Vulkan. */
RB_TEST(math, ortho_keeps_y_pointing_down) {
    rb_mat4 m = rb_mat4_ortho(-2.0f, 2.0f, 10.0f, 20.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){-2.0f, 10.0f}), -1.0f, -1.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){2.0f, 20.0f}), 1.0f, 1.0f);
    EXPECT_VEC2_NEAR(transform(m, (rb_vec2){0.0f, 17.5f}), 0.0f, 0.5f);
}

/* The layout GLSL expects: scales on the diagonal, the translation in the last column. */
RB_TEST(math, ortho_is_column_major) {
    rb_mat4 m = rb_mat4_ortho(0.0f, 4.0f, 0.0f, 2.0f);
    RB_EXPECT_NEAR(m.m[0], 0.5f, 1e-7f);
    RB_EXPECT_NEAR(m.m[5], 1.0f, 1e-7f);
    RB_EXPECT_NEAR(m.m[10], 1.0f, 1e-7f);
    RB_EXPECT_NEAR(m.m[12], -1.0f, 1e-7f);
    RB_EXPECT_NEAR(m.m[13], -1.0f, 1e-7f);
    RB_EXPECT_NEAR(m.m[15], 1.0f, 1e-7f);
    /* Row 3 is (0, 0, 0, 1): w stays 1, nothing is divided by perspective. */
    RB_EXPECT_NEAR(m.m[3], 0.0f, 1e-7f);
    RB_EXPECT_NEAR(m.m[7], 0.0f, 1e-7f);
    RB_EXPECT_NEAR(m.m[11], 0.0f, 1e-7f);
    RB_EXPECT_NEAR(m.m[4], 0.0f, 1e-7f);
    RB_EXPECT_NEAR(m.m[1], 0.0f, 1e-7f);
}

/* ============================================================================
 * Rectangles
 * ========================================================================== */

RB_TEST(math, a_rectangle_contains_its_inside_and_its_edges) {
    rb_rect r = {2.0f, 3.0f, 4.0f, 1.0f};
    RB_EXPECT(rb_rect_contains(r, (rb_vec2){4.0f, 3.5f}));
    RB_EXPECT(rb_rect_contains(r, (rb_vec2){2.0f, 3.0f}));
    RB_EXPECT(rb_rect_contains(r, (rb_vec2){6.0f, 4.0f}));
    RB_EXPECT(!rb_rect_contains(r, (rb_vec2){1.99f, 3.5f}));
    RB_EXPECT(!rb_rect_contains(r, (rb_vec2){6.01f, 3.5f}));
    RB_EXPECT(!rb_rect_contains(r, (rb_vec2){4.0f, 2.99f}));
    RB_EXPECT(!rb_rect_contains(r, (rb_vec2){4.0f, 4.01f}));
    /* Without an area, not even its own corner. */
    RB_EXPECT(!rb_rect_contains((rb_rect){2.0f, 3.0f, 0.0f, 1.0f}, (rb_vec2){2.0f, 3.5f}));
    RB_EXPECT(!rb_rect_contains((rb_rect){2.0f, 3.0f, 4.0f, 0.0f}, (rb_vec2){3.0f, 3.0f}));
}

RB_TEST(math, rectangles_overlap_when_they_share_a_part) {
    const rb_rect r = {2.0f, 3.0f, 4.0f, 2.0f};
    const struct {
        rb_rect other;
        bool    overlaps;
    } cases[] = {
        {{5.0f, 4.0f, 4.0f, 4.0f}, true},  {{3.0f, 3.5f, 1.0f, 1.0f}, true},  /* inside */
        {{0.0f, 0.0f, 9.0f, 9.0f}, true},                                     /* around */
        {{6.0f, 3.0f, 4.0f, 2.0f}, false}, {{2.0f, 5.0f, 4.0f, 2.0f}, false}, /* side by side */
        {{7.0f, 3.0f, 4.0f, 2.0f}, false}, {{2.0f, 6.0f, 4.0f, 2.0f}, false},
        {{3.0f, 4.0f, 0.0f, 1.0f}, false}, {{3.0f, 4.0f, 1.0f, 0.0f}, false}, /* no area */
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        RB_EXPECT(rb_rect_overlaps(r, cases[i].other) == cases[i].overlaps);
        RB_EXPECT(rb_rect_overlaps(cases[i].other, r) == cases[i].overlaps);
    }
}

RB_TEST(math, a_rects_center_is_half_its_size_from_its_corner) {
    rb_vec2 center = rb_rect_center((rb_rect){-2.0f, 3.0f, 5.0f, 1.0f});
    RB_EXPECT_NEAR(center.x, 0.5, 0.0);
    RB_EXPECT_NEAR(center.y, 3.5, 0.0);
}
