/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The font drawn in an image: from a grid of cells to a glyph source. */
#include "text/font_image.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

_Static_assert(RB_FONT_IMAGE_COLUMNS *RB_FONT_IMAGE_ROWS == RB_FONT_GLYPH_COUNT,
               "a cell for each glyph");

/* A cell of the image: its first pixel and its size. */
typedef struct image_cell {
    const u8 *pixels;
    usize     stride; /* bytes from a row to the next */
    u32       width;
    u32       height;
} image_cell;

static u8 image_alpha(const image_cell *cell, u32 x, u32 y) {
    return cell->pixels[y * cell->stride + (usize)x * 4 + 3];
}

/* The columns that have something: from *first, how many. 0 when the cell is empty. */
static u32 image_measure(const image_cell *cell, u32 *first) {
    u32 begin = cell->width;
    u32 end = 0;
    for (u32 y = 0; y < cell->height; ++y) {
        for (u32 x = 0; x < cell->width; ++x) {
            if (image_alpha(cell, x, y) != 0) {
                begin = x < begin ? x : begin;
                end = x + 1 > end ? x + 1 : end;
            }
        }
    }
    *first = begin;
    return end > begin ? end - begin : 0;
}

const char *rb_font_image_source(rb_font_source *source, u8 *coverage, const rb_image *image,
                                 const rb_font_image_desc *desc) {
    if (image->width % RB_FONT_IMAGE_COLUMNS != 0 || image->height % RB_FONT_IMAGE_ROWS != 0) {
        return "its size is not that of 16 columns and 6 rows of equal cells";
    }
    const u32 width = image->width / RB_FONT_IMAGE_COLUMNS;
    const u32 height = image->height / RB_FONT_IMAGE_ROWS;
    const u32 baseline = desc->baseline != 0 ? desc->baseline : height;
    if (baseline > height) {
        return "its baseline is below the cells";
    }
    const usize stride = (usize)image->width * 4;
    for (u32 i = 0; i < RB_FONT_GLYPH_COUNT; ++i) {
        const image_cell cell = {.pixels = image->pixels +
                                           (usize)(i / RB_FONT_IMAGE_COLUMNS) * height * stride +
                                           (usize)(i % RB_FONT_IMAGE_COLUMNS) * width * 4,
                                 .stride = stride,
                                 .width = width,
                                 .height = height};
        /* The last cell is the missing glyph, which is the table's first. */
        const u32 g = i + 1 < RB_FONT_GLYPH_COUNT ? i + 1 : RB_FONT_GLYPH_MISSING;
        u32       first;
        u32       ink = image_measure(&cell, &first);
        source->images[g] = (rb_glyph_image){ink, height, coverage};
        source->glyphs[g] =
            (rb_glyph){.offset = {0.0f, -(f32)baseline}, .advance = (f32)ink + (f32)desc->spacing};
        for (u32 y = 0; y < height; ++y) {
            for (u32 x = 0; x < ink; ++x) {
                *coverage++ = image_alpha(&cell, first + x, y);
            }
        }
    }

    const u32 space = RB_FONT_GLYPH_INDEX(' ');
    if (source->images[space].width != 0) {
        return "the first cell, the space's, is not empty: the background must be transparent";
    }
    if (source->images[RB_FONT_GLYPH_MISSING].width == 0) {
        return "the last cell is empty: it is shown in place of the characters that are missing";
    }
    source->glyphs[space].advance = (f32)desc->space_width + (f32)desc->spacing;
    for (u32 g = space + 1; g < RB_FONT_GLYPH_COUNT; ++g) {
        if (source->images[g].width == 0) {
            source->images[g] = source->images[RB_FONT_GLYPH_MISSING];
            source->glyphs[g] = source->glyphs[RB_FONT_GLYPH_MISSING];
        }
    }
    source->metrics =
        (rb_font_metrics){(f32)baseline, (f32)(height - baseline), (f32)desc->line_gap};
    source->atlas_width = image->width;
    source->filter = RB_TEXTURE_FILTER_NEAREST;
    return NULL;
}

rb_font *rb_font_create_from_image(rb_allocator allocator, rb_renderer *renderer,
                                   const rb_image *image, const rb_font_image_desc *desc,
                                   rb_string name) {
    RB_ASSERT(image != NULL && image->width != 0 && image->height != 0);
    RB_ASSERT(desc != NULL);
    const usize size = (usize)image->width * image->height;
    u8         *coverage = RB_ALLOC_ARRAY(allocator, u8, size, RB_MEMORY_TAG_TEXT);
    if (coverage == NULL) {
        return NULL;
    }
    rb_font_source source;
    const char    *reason = rb_font_image_source(&source, coverage, image, desc);
    rb_font       *font = NULL;
    if (reason == NULL) {
        font = rb_font_create_from_source(allocator, renderer, &source);
    } else {
        RB_LOG_ERROR("Font \"" RB_STRING_FMT "\" refused, %ux%u: %s", RB_STRING_ARG(name),
                     image->width, image->height, reason);
    }
    RB_FREE_ARRAY(allocator, coverage, u8, size, RB_MEMORY_TAG_TEXT);
    return font;
}
