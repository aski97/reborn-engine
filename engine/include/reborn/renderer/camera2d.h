/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * 2D camera: which part of the world the game shows, in world units of its own
 * choice, independent of the window's resolution.
 *
 *   rb_camera2d camera = rb_camera2d_make((rb_vec2){8, 4.5f}, (rb_vec2){16, 9});
 *   rb_renderer_set_camera(renderer, &camera);    // draws below are in world units
 *
 * The design area (`size`) is shown whole at zoom 1, as large as the window (or
 * the camera's viewport) allows, with bars where the aspect differs
 * (letterbox). World y points down, like window pixels.
 *
 * Every function is pure: the game keeps the camera. Callable from any thread.
 * A camera's size and zoom must be positive (RB_ASSERT).
 */
#ifndef RB_RENDERER_CAMERA2D_H
#define RB_RENDERER_CAMERA2D_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>

/**
 * A camera. Build it with rb_camera2d_make, then change its fields: a
 * zero-initialized one is not valid.
 */
typedef struct rb_camera2d {
    rb_vec2 center; /* world point at the middle of the area shown */
    rb_vec2 size;   /* the design area in world units, positive */
    /*
     * Positive: the area shown is size / zoom around center. 2 shows half the width
     * and half the height, everything twice as big.
     */
    f32 zoom;
    /*
     * Where in the window the camera draws, in window pixels like
     * rb_mouse_position: the design area fits inside it, bars around. No area
     * (the default, or not finite): the whole window. Its edges round to whole
     * pixels; it may reach past the window, which clips what is drawn.
     */
    rb_rect viewport;
} rb_camera2d;

/** A camera showing `size` world units around `center`, zoom 1, over the whole window. */
RB_API rb_camera2d rb_camera2d_make(rb_vec2 center, rb_vec2 size);

/**
 * The world point under a point of the window: where a click lands.
 *
 * @param target the window's size in pixels (rb_window_get_size)
 * @param point in window pixels, as rb_mouse_position
 * @return outside the area shown for a point on the bars or outside the
 *     viewport; the camera's center when the window or the viewport has no
 *     pixels
 */
RB_API rb_vec2 rb_camera2d_screen_to_world(const rb_camera2d *camera, rb_vec2 target,
                                           rb_vec2 point);

/**
 * Where a world point appears in the window: the inverse of
 * rb_camera2d_screen_to_world.
 *
 * @param target the window's size in pixels (rb_window_get_size)
 * @return window pixels, with a fraction; on the bars or off the window for a
 *     point outside the area shown; (0, 0) when the window has no pixels
 */
RB_API rb_vec2 rb_camera2d_world_to_screen(const rb_camera2d *camera, rb_vec2 target,
                                           rb_vec2 point);

/**
 * The world the camera shows, without the bars: what is outside it is not seen,
 * and drawing only what falls inside is enough (a map's cells).
 *
 * @param target the window's size in pixels (rb_window_get_size)
 * @return the area exactly as drawn: a hair more or less than `size / zoom`, as
 *     what is inside the bars ends on whole pixels; `size / zoom` around the
 *     center when the window or the viewport has no pixels
 */
RB_API rb_rect rb_camera2d_shown_rect(const rb_camera2d *camera, rb_vec2 target);

/* ============================================================================
 * Moving a camera
 *
 * A camera in, a camera out. The clock is the game's: a flight is a blend of two
 * cameras with an eased t (rb_smoothstep). To follow something, at every step:
 *
 *   camera.center = rb_vec2_damp(camera.center, farmer, 8.0f, dt);
 *   camera = rb_camera2d_keep_inside(&camera, window, garden);
 * ========================================================================== */

/** What rb_camera2d_fit shows. Every field defaults to zero. */
typedef struct rb_camera2d_fit_desc {
    rb_rect rect;   /* the world area to show whole; no area: only the center moves */
    f32     margin; /* window pixels kept free on each side of it */
    /*
     * The pixels a world unit covers are rounded down to a whole number: bitmap
     * text and pixel art drawn at whole multiples stay sharp. Below one pixel a
     * unit nothing is rounded: the rectangle is still shown whole.
     */
    bool whole_pixels;
} rb_camera2d_fit_desc;

/**
 * The same camera centered on a rectangle, its zoom the largest that shows it
 * whole. Size and viewport stay.
 *
 * @param target the window's size in pixels (rb_window_get_size)
 * @return only the center changed when the rectangle has no area, or the
 *     window, the viewport or the room left by the margin has no pixels
 */
RB_API rb_camera2d rb_camera2d_fit(const rb_camera2d *camera, rb_vec2 target,
                                   const rb_camera2d_fit_desc *desc);

/**
 * The same camera at another zoom, moved so that the world point under `point`
 * stays under it: how maps and editors zoom with the wheel.
 *
 * @param target the window's size in pixels (rb_window_get_size)
 * @param point in window pixels, as rb_mouse_position
 * @param zoom positive (RB_ASSERT): limiting it is the caller's
 */
RB_API rb_camera2d rb_camera2d_zoom_at(const rb_camera2d *camera, rb_vec2 target, rb_vec2 point,
                                       f32 zoom);

/**
 * The camera `t` of the way from `a` to `b`: 0 gives a, 1 gives b. Center, size
 * and viewport go in a straight line; the zoom by equal factors in equal times
 * (from 0.5 to 2 it is 1 halfway, not 1.25).
 *
 * A viewport with no area blends as it is, not as the whole window: give one to
 * both cameras or to neither.
 *
 * @param t not limited: beyond 0 and 1 the lines go on, and a size may stop
 *     being positive
 */
RB_API rb_camera2d rb_camera2d_blend(const rb_camera2d *a, const rb_camera2d *b, f32 t);

/**
 * The same camera, its center moved as little as needed for the area shown to
 * stay inside `bounds`: near the edge of a map the camera stops, and nothing
 * past the map is seen. On an axis where the bounds are smaller than the area
 * shown, it is centered on them.
 *
 * @param target the window's size in pixels (rb_window_get_size)
 * @param bounds in world units; no area: the camera as it is
 */
RB_API rb_camera2d rb_camera2d_keep_inside(const rb_camera2d *camera, rb_vec2 target,
                                           rb_rect bounds);

#endif /* RB_RENDERER_CAMERA2D_H */
