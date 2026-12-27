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

bool rb_sprite_is_sliced(const rb_sprite *sprite) {
    const rb_sprite_slice *slice = &sprite->slice;
    return slice->left > 0.0f || slice->top > 0.0f || slice->right > 0.0f || slice->bottom > 0.0f;
}

/* Asked this way round, NaN is no cut too. */
static f32 sprite_cut(f32 cut) {
    return cut > 0.0f ? cut : 0.0f;
}

/* How much two corners must shrink to fit in `length`: 1 when they do. */
static f32 sprite_corners_fit(f32 first, f32 last, f32 length) {
    f32 needed = first + last;
    return needed > length ? length / needed : 1.0f;
}

/* Where a region `length` long begins, is cut and ends. */
static void sprite_cut_region(f32 first, f32 last, f32 length, f32 cuts[4]) {
    cuts[0] = 0.0f;
    cuts[1] = first;
    cuts[2] = length - last;
    cuts[3] = length;
    if (cuts[1] > cuts[2]) {
        /*
         * Past each other, they would show the middle turned inside out. They meet
         * between two pixels, not inside one: a piece may read all of the pixel it
         * ends in, and a very thin one the next too, outside the region.
         */
        cuts[1] = cuts[2] = fminf(roundf(length * (first / (first + last))), length);
    }
}

/*
 * A power of two so large that floats hold every multiple of it up to twice
 * `reach`, and so small that no pixel notices: under a millionth of `reach`.
 */
static f32 sprite_step(f32 reach) {
    return isnormal(reach) ? ldexpf(1.0f, ilogbf(reach) - 22) : 1.0f;
}

static rb_vec2 sprite_snap(rb_vec2 v, f32 step) {
    return (rb_vec2){roundf(v.x / step) * step, roundf(v.y / step) * step};
}

u32 rb_sprite_pieces_make(const rb_sprite *sprite, rb_rect source,
                          rb_sprite_piece pieces[RB_SPRITE_MAX_PIECES]) {
    rb_vec2 region = {fabsf(source.width), fabsf(source.height)};
    rb_rect rect = rb_sprite_rect(sprite);
    rb_vec2 size = {fabsf(rect.width), fabsf(rect.height)};

    /* From where the quad begins: a mirrored region begins with the image's other side. */
    const rb_sprite_slice *slice = &sprite->slice;
    bool                   back_x = source.width < 0.0f;
    bool                   back_y = source.height < 0.0f;
    f32                    source_x[4];
    f32                    source_y[4];
    sprite_cut_region(sprite_cut(back_x ? slice->right : slice->left),
                      sprite_cut(back_x ? slice->left : slice->right), region.x, source_x);
    sprite_cut_region(sprite_cut(back_y ? slice->bottom : slice->top),
                      sprite_cut(back_y ? slice->top : slice->bottom), region.y, source_y);

    /* One scale for both directions, or the corners would lose their shape. */
    f32 scale = sprite->slice_scale > 0.0f ? sprite->slice_scale : 1.0f;
    scale *=
        fminf(sprite_corners_fit(source_x[1] * scale, (region.x - source_x[2]) * scale, size.x),
              sprite_corners_fit(source_y[1] * scale, (region.y - source_y[2]) * scale, size.y));
    f32 place_x[] = {0.0f, source_x[1] * scale, size.x - (region.x - source_x[2]) * scale, size.x};
    f32 place_y[] = {0.0f, source_y[1] * scale, size.y - (region.y - source_y[2]) * scale, size.y};

    /*
     * Along the edges of the turned quad, a unit at a time: lengths, not fractions
     * of the edge, so that upright and at whole positions the cuts are whole too.
     *
     * A piece must end on the very floats the next begins on, or a pixel between
     * them is left out, or drawn twice. The shader finds the end by adding the
     * edges to the origin: with all of them multiples of one step, no sum rounds.
     */
    rb_vec2 origin = rb_sprite_quad_make(rect, sprite->rotation).origin;
    rb_vec2 along = rb_vec2_from_angle(sprite->rotation);
    rb_vec2 unit_x = rb_vec2_scale(along, rect.width < 0.0f ? -1.0f : 1.0f);
    rb_vec2 unit_y = rb_vec2_scale((rb_vec2){-along.y, along.x}, rect.height < 0.0f ? -1.0f : 1.0f);
    f32     step = sprite_step(fmaxf(fabsf(origin.x), fabsf(origin.y)) + size.x + size.y);
    rb_vec2 along_x[4];
    rb_vec2 along_y[4];
    for (u32 i = 0; i < 4; ++i) {
        along_x[i] = sprite_snap(rb_vec2_scale(unit_x, place_x[i]), step);
        along_y[i] = sprite_snap(rb_vec2_scale(unit_y, place_y[i]), step);
    }
    origin = sprite_snap(origin, step);

    f32 way_x = back_x ? -1.0f : 1.0f;
    f32 way_y = back_y ? -1.0f : 1.0f;
    u32 count = 0;
    for (u32 row = 0; row < 3; ++row) {
        for (u32 column = 0; column < 3; ++column) {
            if (!(place_x[column + 1] > place_x[column] && place_y[row + 1] > place_y[row])) {
                continue;
            }
            pieces[count++] = (rb_sprite_piece){
                .corners = {rb_vec2_add(origin, rb_vec2_add(along_x[column], along_y[row])),
                            rb_vec2_sub(along_x[column + 1], along_x[column]),
                            rb_vec2_sub(along_y[row + 1], along_y[row])},
                .source = {source.x + way_x * source_x[column], source.y + way_y * source_y[row],
                           way_x * (source_x[column + 1] - source_x[column]),
                           way_y * (source_y[row + 1] - source_y[row])},
            };
        }
    }
    return count;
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
