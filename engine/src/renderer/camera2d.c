/*
 * 2D camera (ADR 0016): pure math on the CPU, shared by every backend and by
 * the game's mouse conversion, so both agree on where the field is.
 */
#include "renderer/camera2d_internal.h"

#include <reborn/assert.h>
#include <reborn/random.h>

#include <math.h>

/* NaN fails `> 0` too: a camera that would divide by zero or poison every vertex. */
#define CAMERA_IS_VALID(camera)                                                                    \
    ((camera)->size.x > 0.0f && (camera)->size.y > 0.0f && (camera)->zoom > 0.0f)

/*
 * The area shown, in world units: the design size over the zoom. One
 * expression for every user, so the projection, the pixel size and the mouse
 * conversions round it the same way.
 */
static rb_vec2 camera_shown(const rb_camera2d *camera) {
    return rb_vec2_scale(camera->size, 1.0f / camera->zoom);
}

/* The corner of that area, for the same reason. */
static rb_vec2 camera_top_left(const rb_camera2d *camera) {
    return rb_vec2_sub(camera->center, rb_vec2_scale(camera_shown(camera), 0.5f));
}

rb_camera2d rb_camera2d_make(rb_vec2 center, rb_vec2 size) {
    return (rb_camera2d){.center = center, .size = size, .zoom = 1.0f};
}

/*
 * A viewport's edge, rounded to a whole pixel. Clamped first: a float beyond
 * i32's range would make the cast undefined, and 2^24 pixels is past any window.
 */
#define CAMERA_EDGE_LIMIT 16777216.0f

static i32 camera_edge(f32 v) {
    return (i32)lroundf(rb_clamp(v, -CAMERA_EDGE_LIMIT, CAMERA_EDGE_LIMIT));
}

/* Where the field may go (ADR 0034): the viewport in whole pixels, or the whole target. */
static rb_camera2d_field camera_area(const rb_camera2d *camera, u32 width, u32 height) {
    rb_rect v = camera->viewport;
    /* NaN fails every comparison: no area, like the zero default. */
    bool has_area = v.width > 0.0f && v.height > 0.0f && isfinite(v.x) && isfinite(v.y) &&
                    isfinite(v.width) && isfinite(v.height);
    if (!has_area) {
        return (rb_camera2d_field){0, 0, width, height};
    }
    /* Each edge rounded, not the size: neighboring viewports then share their border pixel. */
    i32 left = camera_edge(v.x);
    i32 top = camera_edge(v.y);
    i32 right = camera_edge(v.x + v.width);
    i32 bottom = camera_edge(v.y + v.height);
    /* Rounding and clamping keep the order: right >= left, bottom >= top. */
    return (rb_camera2d_field){left, top, (u32)(right - left), (u32)(bottom - top)};
}

rb_camera2d_field rb_camera2d_field_rect(const rb_camera2d *camera, u32 width, u32 height) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    rb_camera2d_field area = camera_area(camera, width, height);
    /* Pixels per world unit: the axis that runs out of room first sets it, the other gets bars. */
    f32 per_x = (f32)area.width / camera->size.x;
    f32 per_y = (f32)area.height / camera->size.y;
    f32 scale = per_x < per_y ? per_x : per_y;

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

rb_mat4 rb_camera2d_projection(const rb_camera2d *camera, rb_camera2d_field field, u32 width,
                               u32 height) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    rb_vec2 shown = camera_shown(camera);
    rb_vec2 top_left = camera_top_left(camera);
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

f32 rb_camera2d_pixel_size(const rb_camera2d *camera, rb_camera2d_field field) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    if (field.width == 0 || field.height == 0) {
        return 0.0f;
    }
    rb_vec2 shown = camera_shown(camera);
    f32     across = shown.x / (f32)field.width;
    f32     down = shown.y / (f32)field.height;
    return across > down ? across : down;
}

rb_vec2 rb_camera2d_screen_to_world(const rb_camera2d *camera, rb_vec2 target, rb_vec2 point) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    /* Negative or NaN sizes count as none; the casts below need non-negative values. */
    if (!(target.x >= 1.0f && target.y >= 1.0f)) {
        return camera->center;
    }
    /* The same whole-pixel rectangle the renderer draws into, so a click lands where it looks. */
    rb_camera2d_field field = rb_camera2d_field_rect(camera, (u32)target.x, (u32)target.y);
    if (field.width == 0 || field.height == 0) {
        return camera->center;
    }
    rb_vec2 shown = camera_shown(camera);
    rb_vec2 top_left = camera_top_left(camera);
    /* Where the point is across the field, 0 at its top-left corner and 1 at the opposite one. */
    rb_vec2 across = {
        (point.x - (f32)field.x) / (f32)field.width,
        (point.y - (f32)field.y) / (f32)field.height,
    };
    return rb_vec2_add(top_left, rb_vec2_mul(across, shown));
}

rb_vec2 rb_camera2d_world_to_screen(const rb_camera2d *camera, rb_vec2 target, rb_vec2 point) {
    RB_ASSERT(camera != NULL);
    RB_ASSERT(CAMERA_IS_VALID(camera));
    if (!(target.x >= 1.0f && target.y >= 1.0f)) {
        return (rb_vec2){0.0f, 0.0f};
    }
    /* The same field as screen_to_world, run backwards: both must agree to the pixel. */
    rb_camera2d_field field = rb_camera2d_field_rect(camera, (u32)target.x, (u32)target.y);
    rb_vec2           shown = camera_shown(camera);
    rb_vec2           top_left = camera_top_left(camera);
    rb_vec2           across = {(point.x - top_left.x) / shown.x, (point.y - top_left.y) / shown.y};
    return (rb_vec2){(f32)field.x + across.x * (f32)field.width,
                     (f32)field.y + across.y * (f32)field.height};
}

/* ============================================================================
 * Moving a camera (ADR 0035)
 * ========================================================================== */

/*
 * A hair over the pixels per unit before rounding down: 1280 / 640 computed in
 * floats may come out as 1.9999999, which must still be 2.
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
    f32 base_x = (f32)field.width / camera->size.x;
    f32 base_y = (f32)field.height / camera->size.y;
    out.zoom = fit / (base_x < base_y ? base_x : base_y);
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

/* exp and log turn ratios into differences: a straight line between logarithms is a steady factor.
 */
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

/* Two lines of noise from one seed: the axes wander apart, not along a diagonal. */
rb_camera2d rb_camera2d_shake(const rb_camera2d *camera, const rb_camera2d_shake_desc *desc) {
    RB_ASSERT(camera != NULL && desc != NULL);
    RB_ASSERT_MSG(desc->frequency > 0.0f, "frequency %f is not positive", (double)desc->frequency);
    f32         trauma = rb_clamp(desc->trauma, 0.0f, 1.0f);
    f32         reach = desc->max_offset * trauma * trauma;
    f32         x = desc->time * desc->frequency;
    rb_camera2d out = *camera;
    out.center.x += reach * rb_noise_1d(desc->seed * 2u, x);
    out.center.y += reach * rb_noise_1d(desc->seed * 2u + 1u, x);
    return out;
}
