/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * 2D camera (ADR 0016): which part of the world the game shows, in world
 * units of its own choice, independent of the window's resolution.
 *
 *   rb_camera2d camera = rb_camera2d_make((rb_vec2){8, 4.5f}, (rb_vec2){16, 9});
 *   rb_renderer_set_camera(renderer, &camera);    // draws below are in world units
 *
 * `size` is the design area: always shown whole, as large as the window (or
 * the camera's viewport) allows, with bars where the aspect differs
 * (letterbox). World y points down, like window pixels. Stateless: callable
 * from any thread.
 */
#ifndef RB_RENDERER_CAMERA2D_H
#define RB_RENDERER_CAMERA2D_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>

/* Build it with rb_camera2d_make, then change its fields: fields added later get their default. */
typedef struct rb_camera2d {
    rb_vec2 center; /* world point at the middle of the field */
    rb_vec2 size;   /* the design area in world units, positive */
    /*
     * An effect on top of the design area, positive: the area shown is
     * size / zoom around center. 2 shows half of it, everything twice as big.
     */
    f32 zoom;
    /*
     * Where in the window the camera draws (ADR 0034), in window pixels like
     * rb_mouse_position: the design area fits inside it, bars around. No area
     * (the default, or not finite): the whole window. Its edges round to whole
     * pixels; it may reach past the window, which clips what is drawn.
     */
    rb_rect viewport;
} rb_camera2d;

/* A camera showing `size` around `center`, zoom 1, over the whole window. */
RB_API rb_camera2d rb_camera2d_make(rb_vec2 center, rb_vec2 size);

/*
 * The world point under `point`, given in window pixels as rb_mouse_position
 * (origin top left), for a window of `target` pixels (rb_window_get_size's
 * pixel size). Points on the bars, or outside the viewport, map outside the
 * area shown. A target with no pixels returns `center`.
 */
RB_API rb_vec2 rb_camera2d_screen_to_world(const rb_camera2d *camera, rb_vec2 target,
                                           rb_vec2 point);

/*
 * The inverse: where the world point `point` appears in window pixels, for a
 * window of `target` pixels. Points outside the area shown land on the bars
 * or off the window. A target with no pixels returns (0, 0).
 */
RB_API rb_vec2 rb_camera2d_world_to_screen(const rb_camera2d *camera, rb_vec2 target,
                                           rb_vec2 point);

/* ============================================================================
 * Moving a camera (ADR 0035): pure functions, a camera in and a camera out.
 * The game keeps the state and the clock: a flight is a blend of two cameras
 * with an eased t (rb_smoothstep), on steps or on the wall clock.
 * ========================================================================== */

/* What rb_camera2d_fit shows: fields added later default to zero. */
typedef struct rb_camera2d_fit_desc {
    rb_rect rect;   /* the world area to show whole; no area: only the center moves */
    f32     margin; /* window pixels kept free on each side of it */
    /*
     * A world unit covers a whole number of pixels, rounded down, at least 1:
     * bitmap text and pixel art drawn at whole multiples stay sharp.
     */
    bool whole_pixels;
} rb_camera2d_fit_desc;

/*
 * The same camera centered on `desc->rect`, its zoom the largest that shows
 * the rectangle whole in the field it has in a window of `target` pixels
 * (its viewport, if any). Size and viewport kept. A target, field or room
 * left by the margin with no pixels changes only the center.
 */
RB_API rb_camera2d rb_camera2d_fit(const rb_camera2d *camera, rb_vec2 target,
                                   const rb_camera2d_fit_desc *desc);

/*
 * The same camera at `zoom` (positive; the caller clamps it), moved so the
 * world point under `point` (window pixels) stays under it: how maps and
 * editors zoom with the wheel. A window of `target` pixels, viewport included.
 */
RB_API rb_camera2d rb_camera2d_zoom_at(const rb_camera2d *camera, rb_vec2 target, rb_vec2 point,
                                       f32 zoom);

/*
 * `t` of the way from `a` to `b`: center, size and viewport in a straight
 * line, the zoom by its logarithm, so it grows by the same factor in equal
 * times (from 0.5 to 2 it is 1 halfway, not 1.25). 0 gives a, 1 gives b;
 * beyond, the lines go on, and a size may stop being positive.
 */
RB_API rb_camera2d rb_camera2d_blend(const rb_camera2d *a, const rb_camera2d *b, f32 t);

#endif /* RB_RENDERER_CAMERA2D_H */
