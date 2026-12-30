/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The font drawn in an image: a glyph source that finds each character in its
 * cell of a grid, and measures how wide it is from its pixels.
 */
#ifndef RB_TEXT_FONT_IMAGE_H
#define RB_TEXT_FONT_IMAGE_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>
#include <reborn/core/string.h>
#include <reborn/image/image.h>

#include "text/font_internal.h"

/* The rows are as many as the characters, and the missing glyph after them, need. */
#define RB_FONT_IMAGE_COLUMNS 16u

/* In the image's pixels; the fields of rb_asset_font_desc, which says more. */
typedef struct rb_font_image_desc {
    rb_string characters; /* empty: RB_FONT_ASCII */
    u32       baseline;   /* 0: the cell's bottom */
    u32       space_width;
    u32       spacing;
    u32       line_gap;
} rb_font_image_desc;

/*
 * Fills `source` from `image`, whose size must not be 0: a glyph's coverage is
 * its pixels' alpha, their colors are not read. The coverage is written into
 * `coverage`, as many bytes as the image has pixels: source->images point into
 * it, so it must outlive every use of `source`.
 *
 * Returns why the image is not a font, NULL when it is; `source` is then complete.
 */
const char *rb_font_image_source(rb_font_source *source, u8 *coverage, const rb_image *image,
                                 const rb_font_image_desc *desc);

/*
 * A font from `image`, not kept. `name` is for the log. NULL on failure (logged):
 * the image is not a font, out of memory, the atlas not created.
 */
rb_font *rb_font_create_from_image(rb_allocator allocator, rb_renderer *renderer,
                                   const rb_image *image, const rb_font_image_desc *desc,
                                   rb_string name);

#endif /* RB_TEXT_FONT_IMAGE_H */
