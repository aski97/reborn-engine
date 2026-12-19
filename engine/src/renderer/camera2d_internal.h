/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the renderer needs from a camera: where its field lands in the image and
 * the projection that puts the world there. Backend-independent.
 */
#ifndef RB_RENDERER_CAMERA2D_INTERNAL_H
#define RB_RENDERER_CAMERA2D_INTERNAL_H

#include <reborn/renderer/camera2d.h>
#include <reborn/core/math.h>

/*
 * A rectangle of whole pixels, origin at the image's top left. Signed: a
 * viewport partly off the image puts its field there too.
 */
typedef struct rb_camera2d_field {
    i32 x, y;
    u32 width, height;
} rb_camera2d_field;

/*
 * The largest rectangle with the aspect of the camera's `size` that fits its
 * viewport (the whole target of `width` x `height` pixels without one),
 * centered: the rest are the bars. Whole pixels, so the scissor and the mouse
 * conversions cover the same ones. Can be 0 wide or high when the target or
 * the viewport is (or the aspect is extreme).
 */
rb_camera2d_field rb_camera2d_field_rect(const rb_camera2d *camera, u32 width, u32 height);

/*
 * World to normalized coordinates over the whole target of `width` x `height`
 * pixels, such that the area shown (size / zoom around center) lands on the
 * camera's field: the renderer's viewport stays the whole image, so a field
 * larger than the device's viewport limit or partly off the image needs no
 * special case. Any finite view for an empty field or target.
 *
 * A world unit covers as many pixels across as down: the field's rounding to
 * whole pixels shows or hides a fraction of a pixel at its edges, it does not
 * stretch the world.
 */
rb_mat4 rb_camera2d_projection(const rb_camera2d *camera, u32 width, u32 height);

/* How much of the world one pixel covers, in world units. 0 for a field with no pixels. */
f32 rb_camera2d_pixel_size(const rb_camera2d *camera, u32 width, u32 height);

#endif /* RB_RENDERER_CAMERA2D_INTERNAL_H */
