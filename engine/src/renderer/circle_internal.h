/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the renderer works out for a circle before the GPU sees it (ADR 0029):
 * the shape as the shader measures it, and the square drawn around it.
 * Backend-independent and pure, like the sprite's geometry: tested without a GPU.
 */
#ifndef RB_RENDERER_CIRCLE_INTERNAL_H
#define RB_RENDERER_CIRCLE_INTERNAL_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/renderer/renderer.h>

typedef struct rb_circle_shape {
    rb_vec2 center;
    f32     outer; /* the radius */
    f32     inner; /* the ring's inner edge; 0: none, filled */
    /* Cosine and sine of the arc's middle: the shader turns pixels into its frame. */
    rb_vec2 middle;
    /*
     * Cosine and sine of half the sweep: the direction of the arc's end in its
     * frame. (-1, 0), half a turn either way, is the whole circle: no ends.
     */
    rb_vec2 half_sweep;
    /* Half the side of the square drawn around the center: the radius plus a pixel. */
    f32 extent;
} rb_circle_shape;

/*
 * `circle` with its defaults resolved (rb_circle), for a space where one pixel
 * measures `pixel_size`: the square drawn reaches a pixel beyond the radius, so
 * the edge's last half pixel of fading is inside it. False when there is
 * nothing to draw (a radius not above 0); *shape is then untouched.
 */
bool rb_circle_shape_make(const rb_circle *circle, f32 pixel_size, rb_circle_shape *shape);

#endif /* RB_RENDERER_CIRCLE_INTERNAL_H */
