/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sprite geometry: the CPU turns the quad, the shader only places corners along
 * two edges.
 */
#include "renderer/sprite_internal.h"

#include <reborn/core/assert.h>

#include <math.h>

rb_rect rb_sprite_rect(const rb_sprite *sprite) {
    rb_rect rect = sprite->rect;
    if (sprite->centered) {
        rect.x -= rect.width * 0.5f;
        rect.y -= rect.height * 0.5f;
    }
    return rect;
}

rb_sprite_quad rb_sprite_quad_make(rb_rect rect, f32 radians) {
    /*
     * Where the top edge points: (cos, sin) from the C library, not the GPU's,
     * accurate at any angle the float holds, where Vulkan guarantees GPU sine
     * and cosine only within [-pi, pi]. The left edge points a quarter turn
     * further, clockwise: (x, y) turned by a quarter is (-y, x). The upright
     * edges (width, 0) and (0, height), turned as rb_vec2_rotate would.
     */
    rb_vec2 along = rb_vec2_from_angle(radians);
    rb_vec2 axis_x = rb_vec2_scale(along, rect.width);
    rb_vec2 axis_y = rb_vec2_scale((rb_vec2){-along.y, along.x}, rect.height);
    /*
     * The center stays put. From the top-left corner it is `half` upright and
     * half the turned diagonal after: the corner moves by the difference.
     * Written as a difference, not as center - turned, because at 0 the two
     * halves are equal bit for bit and the difference is exactly 0, while
     * (x + w/2) - w/2 may round away from x.
     */
    rb_vec2 half = {rect.width * 0.5f, rect.height * 0.5f};
    rb_vec2 turned = rb_vec2_scale(rb_vec2_add(axis_x, axis_y), 0.5f);
    rb_vec2 origin = rb_vec2_add((rb_vec2){rect.x, rect.y}, rb_vec2_sub(half, turned));
    return (rb_sprite_quad){origin, axis_x, axis_y};
}

rb_rect rb_sprite_source(const rb_sprite *sprite, u32 width, u32 height) {
    rb_rect source = sprite->source;
    if (source.width == 0.0f && source.height == 0.0f) {
        source = (rb_rect){0.0f, 0.0f, (f32)width, (f32)height};
    }
    /* Read from its other side, going back. */
    if (sprite->flip_x) {
        source.x += source.width;
        source.width = -source.width;
    }
    if (sprite->flip_y) {
        source.y += source.height;
        source.height = -source.height;
    }
    return source;
}

bool rb_sprite_edges_make(const rb_sprite *sprite, rb_sprite_edges *edges) {
    RB_ASSERT(sprite != NULL && edges != NULL);
    /* Asked this way round, NaN is "none" too: it would poison every pixel. */
    bool has_corners = sprite->corner_radius > 0.0f;
    bool has_border = sprite->border_width > 0.0f;
    f32  width = fabsf(sprite->rect.width);
    f32  height = fabsf(sprite->rect.height);
    f32  half_side = fminf(width, height) * 0.5f;
    if (!(has_corners || has_border) || !(half_side > 0.0f)) {
        return false;
    }
    *edges = (rb_sprite_edges){
        .size = {width, height},
        .corner_radius = has_corners ? fminf(sprite->corner_radius, half_side) : 0.0f,
        .border_width = has_border ? sprite->border_width : 0.0f,
        /* With no width the edge's own fading pixel would still take the border's color. */
        .border_color = has_border ? sprite->border_color : (rb_color){0},
    };
    return true;
}
