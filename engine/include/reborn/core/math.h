/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Math: vectors, angles, rectangles, matrices; clamping and blending.
 *
 *   rb_vec2 p = rb_vec2_add(position, rb_vec2_scale(velocity, dt));
 *
 * Header-only: every function is `static inline`, so each file that includes
 * this header gets its own copy, which the compiler can paste where it is
 * called. Plain `inline`, not RB_INLINE: debug builds keep the calls, so a
 * debugger can step into them. Structs are passed and returned by value: they
 * are small, and expressions nest like the math they write.
 *
 * Angles are in radians; with world y pointing down, a positive angle turns
 * clockwise on screen. Names follow GLSL (clamp, dot, length, normalize,
 * reflect), except lerp, the name games use for GLSL's mix.
 *
 * Stateless: callable from any thread.
 */
#ifndef RB_CORE_MATH_H
#define RB_CORE_MATH_H

/*
 * The C library's: angle brackets never search this header's own folder, so
 * this cannot pick reborn/core/math.h itself. On Linux its functions live in libm,
 * which the engine links PUBLIC: these inline functions call them from the
 * code that includes this header.
 */
#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/core/defines.h>

/* Half a turn, in radians: a whole turn is 2 * RB_PI. */
#define RB_PI 3.14159265358979323846f

/** A point, a displacement or a size: what it means depends on where it is used. */
typedef struct rb_vec2 {
    f32 x, y;
} rb_vec2;

/** An axis-aligned rectangle: its top-left corner and its size, in the space it is used in. */
typedef struct rb_rect {
    f32 x, y;
    f32 width, height;
} rb_rect;

/**
 * 4x4 matrix, column-major: element (row r, column c) is m[c * 4 + r], the
 * order GLSL reads a mat4 in, so it reaches the GPU as is. A translation is in
 * the last column, m[12] and m[13].
 */
typedef struct rb_mat4 {
    f32 m[16];
} rb_mat4;

/* ============================================================================
 * Numbers
 * ========================================================================== */

/**
 * `value` kept within [lo, hi]: lo below it, hi above it. `lo` must not be
 * above `hi`.
 *
 * NaN comes back NaN, as from C++'s and Java's clamp, so a bug that makes one
 * still shows; code that must never pass one on (a color for the GPU) checks
 * for it itself.
 */
static inline f32 rb_clamp(f32 value, f32 lo, f32 hi) {
    RB_ASSERT_MSG(lo <= hi, "[%f, %f] is not a range", (double)lo, (double)hi);
    return value < lo ? lo : value > hi ? hi : value;
}

/* ============================================================================
 * Vectors
 * ========================================================================== */

static inline rb_vec2 rb_vec2_add(rb_vec2 a, rb_vec2 b) {
    return (rb_vec2){a.x + b.x, a.y + b.y};
}

/** The way from `b` to `a`. */
static inline rb_vec2 rb_vec2_sub(rb_vec2 a, rb_vec2 b) {
    return (rb_vec2){a.x - b.x, a.y - b.y};
}

/** `v` made `s` times as long; a negative `s` also turns it the opposite way. */
static inline rb_vec2 rb_vec2_scale(rb_vec2 v, f32 s) {
    return (rb_vec2){v.x * s, v.y * s};
}

/** Component by component: a size in units times pixels per unit on each axis. */
static inline rb_vec2 rb_vec2_mul(rb_vec2 a, rb_vec2 b) {
    return (rb_vec2){a.x * b.x, a.y * b.y};
}

/**
 * How far `a` goes along `b`, times the length of `b`. With `b` a unit vector,
 * the sign says whether `a` moves toward it (> 0), away from it (< 0) or across
 * it (0).
 */
static inline f32 rb_vec2_dot(rb_vec2 a, rb_vec2 b) {
    return a.x * b.x + a.y * b.y;
}

static inline f32 rb_vec2_length(rb_vec2 v) {
    return sqrtf(rb_vec2_dot(v, v));
}

/**
 * The same direction, length 1. The zero vector has no direction and stays
 * zero, never NaN: the caller decides what it means.
 */
static inline rb_vec2 rb_vec2_normalize(rb_vec2 v) {
    f32 length = rb_vec2_length(v);
    if (length <= 0.0f) {
        return (rb_vec2){0.0f, 0.0f};
    }
    return (rb_vec2){v.x / length, v.y / length};
}

/**
 * `v` bounced off a surface: the part of it along the normal is flipped, the
 * part along the surface kept, so the length stays the same.
 *
 * @param normal the way the surface faces, unit length (asserted: a longer one
 *     would change the speed unseen); either side's gives the same result
 */
static inline rb_vec2 rb_vec2_reflect(rb_vec2 v, rb_vec2 normal) {
    /* The tolerance lets through normals written by hand, such as (0.6, 0.8). */
    RB_ASSERT_MSG(fabsf(rb_vec2_dot(normal, normal) - 1.0f) < 1e-3f,
                  "normal (%f, %f) is not unit length", (double)normal.x, (double)normal.y);
    return rb_vec2_sub(v, rb_vec2_scale(normal, 2.0f * rb_vec2_dot(v, normal)));
}

/** The unit vector at `radians` from +x: 0 is (1, 0), RB_PI / 2 is (0, 1), below on screen. */
static inline rb_vec2 rb_vec2_from_angle(f32 radians) {
    return (rb_vec2){cosf(radians), sinf(radians)};
}

/** `v` turned by `radians` about the origin, clockwise on screen for a positive angle. */
static inline rb_vec2 rb_vec2_rotate(rb_vec2 v, f32 radians) {
    f32 c = cosf(radians);
    f32 s = sinf(radians);
    return (rb_vec2){v.x * c - v.y * s, v.x * s + v.y * c};
}

/**
 * The angle of `v` from +x, in [-RB_PI, RB_PI]: rb_vec2_from_angle's inverse
 * (atan2). The zero vector has no direction and gives 0.
 */
static inline f32 rb_vec2_angle(rb_vec2 v) {
    /* Decided here rather than left to the C library, which may report a domain error. */
    if (v.x == 0.0f && v.y == 0.0f) {
        return 0.0f;
    }
    return atan2f(v.y, v.x);
}

/**
 * The same direction as `radians`, in (-RB_PI, RB_PI]. An angle already in
 * range comes back unchanged; NaN stays NaN.
 *
 * The shorter turn from angle a to angle b is rb_angle_wrap(b - a), positive
 * when clockwise; to blend the two, rb_angle_lerp.
 */
static inline f32 rb_angle_wrap(f32 radians) {
    if (radians > -RB_PI && radians <= RB_PI) {
        return radians;
    }
    /* fmodf is exact, so whole turns leave no rounding behind; its sign is the dividend's. */
    f32 turn = 2.0f * RB_PI;
    f32 r = fmodf(radians + RB_PI, turn);
    if (r <= 0.0f) {
        r += turn;
    }
    return r - RB_PI;
}

/* ============================================================================
 * Rectangles
 * ========================================================================== */

static inline rb_vec2 rb_rect_center(rb_rect rect) {
    return (rb_vec2){rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f};
}

/**
 * Whether `point` is inside `rect`, its edges included: a click on the very
 * border counts, as the eye expects. So two rectangles side by side share their
 * common edge; one without a width or a height contains nothing.
 */
static inline bool rb_rect_contains(rb_rect rect, rb_vec2 point) {
    return rect.width > 0.0f && rect.height > 0.0f && point.x >= rect.x &&
           point.x <= rect.x + rect.width && point.y >= rect.y && point.y <= rect.y + rect.height;
}

/**
 * Whether the two have a part in common. Side by side, touching along an edge, they
 * do not; one without a width or a height overlaps nothing.
 */
static inline bool rb_rect_overlaps(rb_rect a, rb_rect b) {
    return a.width > 0.0f && a.height > 0.0f && b.width > 0.0f && b.height > 0.0f &&
           a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
           b.y < a.y + a.height;
}

/* ============================================================================
 * Blending
 * ========================================================================== */

/**
 * `t` of the way from `a` to `b`: 0 gives a, 1 gives b, values beyond extend
 * the line. To draw between two steps of the game, `t` is the `alpha` its
 * render function receives (reborn/app/app.h).
 */
static inline f32 rb_lerp(f32 a, f32 b, f32 t) {
    return a + (b - a) * t;
}

/** rb_lerp on each component. */
static inline rb_vec2 rb_vec2_lerp(rb_vec2 a, rb_vec2 b, f32 t) {
    return (rb_vec2){rb_lerp(a.x, b.x, t), rb_lerp(a.y, b.y, t)};
}

/**
 * `t` of the way from direction `a` to direction `b`, in radians, the shorter
 * way round; in (-RB_PI, RB_PI] whatever the range of the two. From 3.10 to
 * -3.10 it goes through RB_PI, where rb_lerp would sweep back through 0.
 * Opposite directions are as far either way: rounding may pick either one.
 *
 * For where something points, not for how far it has turned: a door opening
 * from 0 to 270 degrees would go 90 the other way. That is rb_lerp's.
 */
static inline f32 rb_angle_lerp(f32 a, f32 b, f32 t) {
    return rb_angle_wrap(a + rb_angle_wrap(b - a) * t);
}

/**
 * What was `a` and runs after `b`, `dt` seconds later: fast while far, slower as
 * it gets there, for a camera that follows or a number that counts up.
 *
 *   camera.center = rb_vec2_damp(camera.center, farmer, 8.0f, dt);
 *
 * While `b` stands still, the same time in any number of calls leads to the same
 * place, at any frame rate; a fixed part of the way at each call (rb_lerp(a, b,
 * 0.1f)) does not. Behind a `b` that moves, the frame rate changes little.
 *
 * @param rate how ready it is, per second, not negative: after 1 / rate seconds
 *     37% of the way is left, after 3 / rate 5%. Of something that keeps moving
 *     it stays behind by a little less than speed / rate. 0 stands still
 * @param dt seconds, not negative
 */
static inline f32 rb_damp(f32 a, f32 b, f32 rate, f32 dt) {
    RB_ASSERT_MSG(rate >= 0.0f && dt >= 0.0f, "rate %f, dt %f: neither may be negative",
                  (double)rate, (double)dt);
    return rb_lerp(a, b, 1.0f - expf(-rate * dt));
}

/** rb_damp on each component. */
static inline rb_vec2 rb_vec2_damp(rb_vec2 a, rb_vec2 b, f32 rate, f32 dt) {
    return (rb_vec2){rb_damp(a.x, b.x, rate, dt), rb_damp(a.y, b.y, rate, dt)};
}

/**
 * GLSL's smoothstep: 0 at or below `edge0`, 1 at or above `edge1`, and between
 * them 3t^2 - 2t^3 of where x is, which leaves and reaches its ends with no
 * speed. Passed through it, the t of a motion starts and stops gently instead
 * of with a jolt. NaN passes, as in rb_clamp. `edge0` must be below `edge1`.
 */
static inline f32 rb_smoothstep(f32 edge0, f32 edge1, f32 x) {
    RB_ASSERT_MSG(edge0 < edge1, "[%f, %f] is not a range", (double)edge0, (double)edge1);
    f32 t = rb_clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/* ============================================================================
 * Matrices
 * ========================================================================== */

/**
 * Orthographic projection: maps the rectangle from (left, top) to (right,
 * bottom) onto Vulkan's normalized coordinates, -1 at its top-left corner and
 * +1 at its bottom-right, y pointing down like window pixels. z is kept at 0.
 * `left` must differ from `right`, `top` from `bottom`.
 *
 *   x' = (x - left) / (right - left) * 2 - 1,  written as  x * sx + tx
 */
static inline rb_mat4 rb_mat4_ortho(f32 left, f32 right, f32 top, f32 bottom) {
    f32     sx = 2.0f / (right - left);
    f32     sy = 2.0f / (bottom - top);
    rb_mat4 result = {{0}};
    result.m[0] = sx;                                /* row 0, column 0 */
    result.m[5] = sy;                                /* row 1, column 1 */
    result.m[10] = 1.0f;                             /* row 2, column 2 */
    result.m[12] = -(right + left) / (right - left); /* row 0, column 3: tx */
    result.m[13] = -(bottom + top) / (bottom - top); /* row 1, column 3: ty */
    result.m[15] = 1.0f;                             /* row 3, column 3: keeps w at 1 */
    return result;
}

#endif /* RB_CORE_MATH_H */
