/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the renderer works out for a sprite before the GPU sees it: the quad as
 * a corner and two edges, the region of the texture it shows, the pieces of one
 * cut in nine, its rounded corners and border.
 * Backend-independent and pure, like the camera's math: tested without a GPU.
 */
#ifndef RB_RENDERER_SPRITE_INTERNAL_H
#define RB_RENDERER_SPRITE_INTERNAL_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/renderer/renderer.h>

/*
 * A parallelogram as the shader draws it: corner (u, v) of the unit square,
 * u and v in 0..1, lands on origin + u * axis_x + v * axis_y. The texture's
 * region follows the same corners, so it turns with the quad.
 */
typedef struct rb_sprite_quad {
    rb_vec2 origin; /* the rectangle's top-left corner, turned */
    rb_vec2 axis_x; /* its top edge, left to right: (width, 0) turned */
    rb_vec2 axis_y; /* its left edge, top to bottom: (0, height) turned */
} rb_sprite_quad;

/* Where the sprite is upright, from its top-left corner whichever way it was placed. */
rb_rect rb_sprite_rect(const rb_sprite *sprite);

/*
 * `rect` turned by `radians` about its center, clockwise on screen for a
 * positive angle. At 0 the result is exactly (x, y), (width, 0), (0, height):
 * no rounding moves an upright quad to other pixels.
 */
rb_sprite_quad rb_sprite_quad_make(rb_rect rect, f32 radians);

/*
 * The region a sprite shows, in the texture's pixels: `source`, or the whole
 * `width` x `height` texture when `source` has no size (both 0, as when the
 * field is left out). A flip turns a side around: it begins at its other end,
 * with the opposite size.
 */
rb_rect rb_sprite_source(const rb_sprite *sprite, u32 width, u32 height);

/* One piece of a sprite cut in nine: a quad of its own, and what it shows. */
typedef struct rb_sprite_piece {
    rb_sprite_quad corners;
    rb_rect        source; /* in the texture's pixels, as rb_sprite_source */
} rb_sprite_piece;

#define RB_SPRITE_MAX_PIECES 9u

/* Whether the sprite's image is cut anywhere (rb_sprite.slice). */
bool rb_sprite_is_sliced(const rb_sprite *sprite);

/*
 * The pieces of a sliced sprite, row by row from the corner its quad begins at:
 * together they cover the quad, each ending exactly where the next begins.
 *
 * `source` is what the sprite shows, from rb_sprite_source. Returns how many: one
 * with no room in the quad is left out, and what it would show with it.
 */
u32 rb_sprite_pieces_make(const rb_sprite *sprite, rb_rect source,
                          rb_sprite_piece pieces[RB_SPRITE_MAX_PIECES]);

/* A sprite's rounded corners and border, as the shader measures them. */
typedef struct rb_sprite_edges {
    rb_vec2  size;          /* the rectangle's sides, positive also when it is mirrored */
    f32      corner_radius; /* at most half the shorter side */
    f32      border_width;  /* 0: no border, and border_color is transparent */
    rb_color border_color;
} rb_sprite_edges;

/*
 * The edges of `sprite`, their values out of range resolved (rb_sprite). False
 * when it has neither rounded corners nor a border, or no area to draw them in:
 * a plain quad; *edges is then untouched.
 */
bool rb_sprite_edges_make(const rb_sprite *sprite, rb_sprite_edges *edges);

#endif /* RB_RENDERER_SPRITE_INTERNAL_H */
