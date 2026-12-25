/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * 2D camera: pure math on the CPU, shared by every backend and by the game's
 * mouse conversion, so both agree on where the field is.
 */
#include "renderer/camera2d_internal.h"

#include <reborn/core/assert.h>

#include <math.h>

/* NaN fails `> 0` too: a camera that would divide by zero or poison every vertex. */
#define CAMERA_IS_VALID(camera)                                                                    \
    ((camera)->size.x > 0.0f && (camera)->size.y > 0.0f && (camera)->zoom > 0.0f)

rb_camera2d rb_camera2d_make(rb_vec2 center, rb_vec2 size) {
    return (rb_camera2d){.center = center, .size = size, .zoom = 1.0f};
}

/*
 * A viewport's edge, rounded to a whole pixel. Clamped first: rounding a float
 * beyond the integer's range gives any value, and 2^24 pixels is past any window.
 */
#define CAMERA_EDGE_LIMIT 16777216.0f

static i32 camera_edge(f32 v) {
    return (i32)lroundf(rb_clamp(v, -CAMERA_EDGE_LIMIT, CAMERA_EDGE_LIMIT));
}

/* Where the field may go: the viewport in whole pixels, or the whole target. */
static rb_camera2d_field camera_area(const rb_camera2d *camera, u32 width, u32 height) {
    rb_rect v = camera->viewport;
    bool    has_area = v.width > 0.0f && v.height > 0.0f && isfinite(v.x) && isfinite(v.y) &&
                       isfinite(v.width) && isfinite(v.height);
    if (!has_area) {
        return (rb_camera2d_field){0, 0, width, height};
    }
    /* Each edge rounded, not the size: neighboring viewports meet without a gap or an overlap. */
    i32 left = camera_edge(v.x);
    i32 top = camera_edge(v.y);
    i32 right = camera_edge(v.x + v.width);
    i32 bottom = camera_edge(v.y + v.height);
    /* Rounding and clamping keep the order: right >= left, bottom >= top. */
    return (rb_camera2d_field){left, top, (u32)(right - left), (u32)(bottom - top)};
}

/* Pixels per world unit at zoom 1: the axis that runs out of room first sets it. */
static f32 camera_base_scale(const rb_camera2d *camera, rb_camera2d_field area) {
    f32 per_x = (f32)area.width / camera->size.x;
    f32 per_y = (f32)area.height / camera->size.y;
    return per_x < per_y ? per_x : per_y;
}

rb_camera2d_field rb_camera2d_field_rect(const rb_camera2d *camera, u32 width, u32 height) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    rb_camera2d_field area = camera_area(camera, width, height);
    /* The other axis gets bars. */
    f32 scale = camera_base_scale(camera, area);

    /* Never negative here: the cast to unsigned is defined (a negative float would not be). */
    rb_camera2d_field field;
    field.width = (u32)roundf(camera->size.x * scale);
    field.height = (u32)roundf(camera->size.y * scale);
    /* The limiting axis comes out as the whole area, give or take a rounding error. */
    field.width = field.width < area.width ? field.width : area.width;
    field.height = field.height < area.height ? field.height : area.height;
    /* Odd leftovers put the extra pixel in the right and bottom bars. */
    field.x = area.x + (i32)((area.width - field.width) / 2);
    field.y = area.y + (i32)((area.height - field.height) / 2);
    return field;
}

/*
 * The field and the world inside it: one for every user, so that the
 * projection and the mouse's conversions agree.
 */
typedef struct camera_view {
    rb_camera2d_field field;
    rb_vec2           shown; /* the world the field covers, in world units */
    rb_vec2           top_left;
} camera_view;

static camera_view camera_view_of(const rb_camera2d *camera, u32 width, u32 height) {
    camera_view view = {.field = rb_camera2d_field_rect(camera, width, height)};
    view.shown = rb_vec2_scale(camera->size, 1.0f / camera->zoom);
    if (view.field.width > 0 && view.field.height > 0) {
        /*
         * The field's sides were rounded, each on its own: the world shown grows
         * or shrinks with them, by a fraction of a pixel, or it would be
         * stretched. Exactly 1 where nothing was rounded.
         */
        f32 scale = camera_base_scale(camera, camera_area(camera, width, height));
        view.shown.x *= (f32)view.field.width / (camera->size.x * scale);
        view.shown.y *= (f32)view.field.height / (camera->size.y * scale);
    }
    view.top_left = rb_vec2_sub(camera->center, rb_vec2_scale(view.shown, 0.5f));
    return view;
}

rb_mat4 rb_camera2d_projection(const rb_camera2d *camera, u32 width, u32 height) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    camera_view       view = camera_view_of(camera, width, height);
    rb_camera2d_field field = view.field;
    rb_vec2           shown = view.shown;
    rb_vec2           top_left = view.top_left;
    if (field.width == 0 || field.height == 0 || width == 0 || height == 0) {
        /* Nothing is drawn (the scissor is empty): the area shown keeps the view finite. */
        return rb_mat4_ortho(top_left.x, top_left.x + shown.x, top_left.y, top_left.y + shown.y);
    }
    /*
     * World units per pixel of the field, then the target's own edges in the
     * world: its left edge is field.x pixels left of the area shown, and so on.
     */
    f32 per_x = shown.x / (f32)field.width;
    f32 per_y = shown.y / (f32)field.height;
    f32 left = top_left.x - (f32)field.x * per_x;
    f32 top = top_left.y - (f32)field.y * per_y;
    return rb_mat4_ortho(left, left + (f32)width * per_x, top, top + (f32)height * per_y);
}

f32 rb_camera2d_pixel_size(const rb_camera2d *camera, u32 width, u32 height) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    camera_view view = camera_view_of(camera, width, height);
    if (view.field.width == 0 || view.field.height == 0) {
        return 0.0f;
    }
    return view.shown.x / (f32)view.field.width;
}

rb_vec2 rb_camera2d_screen_to_world(const rb_camera2d *camera, rb_vec2 target, rb_vec2 point) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    /* Negative or NaN sizes count as none; the casts below need non-negative values. */
    if (!(target.x >= 1.0f && target.y >= 1.0f)) {
        return camera->center;
    }
    /* The same whole-pixel rectangle the renderer draws into, so a click lands where it looks. */
    camera_view       view = camera_view_of(camera, (u32)target.x, (u32)target.y);
    rb_camera2d_field field = view.field;
    if (field.width == 0 || field.height == 0) {
        return camera->center;
    }
    /* Where the point is across the field, 0 at its top-left corner and 1 at the opposite one. */
    rb_vec2 across = {
        (point.x - (f32)field.x) / (f32)field.width,
        (point.y - (f32)field.y) / (f32)field.height,
    };
    return rb_vec2_add(view.top_left, rb_vec2_mul(across, view.shown));
}

rb_vec2 rb_camera2d_world_to_screen(const rb_camera2d *camera, rb_vec2 target, rb_vec2 point) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    if (!(target.x >= 1.0f && target.y >= 1.0f)) {
        return (rb_vec2){0.0f, 0.0f};
    }
    /* The same view as screen_to_world, run backwards: both must agree to the pixel. */
    camera_view       view = camera_view_of(camera, (u32)target.x, (u32)target.y);
    rb_camera2d_field field = view.field;
    rb_vec2           across = {(point.x - view.top_left.x) / view.shown.x,
                                (point.y - view.top_left.y) / view.shown.y};
    return (rb_vec2){(f32)field.x + across.x * (f32)field.width,
                     (f32)field.y + across.y * (f32)field.height};
}

rb_rect rb_camera2d_shown_rect(const rb_camera2d *camera, rb_vec2 target) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    /* Negative or NaN sizes count as none; the casts below need non-negative values. */
    bool        sized = target.x >= 1.0f && target.y >= 1.0f;
    camera_view view =
        camera_view_of(camera, sized ? (u32)target.x : 0u, sized ? (u32)target.y : 0u);
    return (rb_rect){view.top_left.x, view.top_left.y, view.shown.x, view.shown.y};
}

/* ============================================================================
 * Moving a camera
 * ========================================================================== */

/*
 * A hair over the pixels per unit before rounding down: 13 pixels over 26 tiles
 * of 0.1 units come out of floats as 4.9999995, which must still be 5.
 */
#define CAMERA_WHOLE_EPSILON 0.001f

rb_camera2d rb_camera2d_fit(const rb_camera2d *camera, rb_vec2 target,
                            const rb_camera2d_fit_desc *desc) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(desc != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    rb_camera2d out = *camera;
    rb_rect     rect = desc->rect;
    out.center = rb_rect_center(rect);
    /* NaN fails every comparison: treated as no pixels, no area. */
    if (!(target.x >= 1.0f && target.y >= 1.0f && rect.width > 0.0f && rect.height > 0.0f)) {
        return out;
    }
    rb_camera2d_field field = rb_camera2d_field_rect(camera, (u32)target.x, (u32)target.y);
    f32               room_x = (f32)field.width - 2.0f * desc->margin;
    f32               room_y = (f32)field.height - 2.0f * desc->margin;
    if (!(room_x > 0.0f && room_y > 0.0f)) {
        return out;
    }
    /*
     * In pixels per world unit, which a whole fit rounds: the most the room
     * allows, and what zoom 1 gives (the field does not depend on the zoom).
     */
    f32 fit_x = room_x / rect.width;
    f32 fit_y = room_y / rect.height;
    f32 fit = fit_x < fit_y ? fit_x : fit_y;
    if (desc->whole_pixels && fit >= 1.0f) {
        fit = floorf(fit + CAMERA_WHOLE_EPSILON);
    }
    out.zoom = fit / camera_base_scale(camera, camera_area(camera, (u32)target.x, (u32)target.y));
    return out;
}

/*
 * The point's distance from the center, in world units, scales by z / z'
 * when the zoom goes from z to z': in pixels it stays the same.
 */
rb_camera2d rb_camera2d_zoom_at(const rb_camera2d *camera, rb_vec2 target, rb_vec2 point,
                                f32 zoom) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    RB_ASSERT_MSG(zoom > 0.0f, "zoom %f is not positive", (double)zoom);
    rb_camera2d out = *camera;
    rb_vec2     world = rb_camera2d_screen_to_world(camera, target, point);
    rb_vec2     offset = rb_vec2_scale(rb_vec2_sub(world, camera->center), camera->zoom / zoom);
    out.center = rb_vec2_sub(world, offset);
    out.zoom = zoom;
    return out;
}

/* A straight line between the zooms' logarithms grows by equal factors in equal times. */
rb_camera2d rb_camera2d_blend(const rb_camera2d *a, const rb_camera2d *b, f32 t) {
    RB_ASSERT(a != NULL && b != NULL);
    RB_ASSERT(CAMERA_IS_VALID(a) && CAMERA_IS_VALID(b));
    rb_camera2d out;
    out.center = rb_vec2_lerp(a->center, b->center, t);
    out.size = rb_vec2_lerp(a->size, b->size, t);
    out.zoom = expf(rb_lerp(logf(a->zoom), logf(b->zoom), t));
    out.viewport = (rb_rect){rb_lerp(a->viewport.x, b->viewport.x, t),
                             rb_lerp(a->viewport.y, b->viewport.y, t),
                             rb_lerp(a->viewport.width, b->viewport.width, t),
                             rb_lerp(a->viewport.height, b->viewport.height, t)};
    return out;
}

/*
 * One axis: the center of `shown` units that stay between `start` and `start +
 * length`. Measured from the middle, where the way free is never negative: two
 * limits worked out each on its own could cross by a rounding error.
 */
static f32 camera_center_inside(f32 center, f32 shown, f32 start, f32 length) {
    f32 middle = start + length * 0.5f;
    f32 room = length > shown ? (length - shown) * 0.5f : 0.0f;
    return rb_clamp(center, middle - room, middle + room);
}

rb_camera2d rb_camera2d_keep_inside(const rb_camera2d *camera, rb_vec2 target, rb_rect bounds) {
    RB_ASSERT(camera != NULL);
    rb_camera2d out = *camera;
    rb_rect     shown = rb_camera2d_shown_rect(camera, target);
    if (bounds.width > 0.0f && bounds.height > 0.0f) {
        out.center.x = camera_center_inside(camera->center.x, shown.width, bounds.x, bounds.width);
        out.center.y =
            camera_center_inside(camera->center.y, shown.height, bounds.y, bounds.height);
    }
    return out;
}
