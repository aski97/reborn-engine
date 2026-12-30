/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The font drawn in an image: from a grid of cells to a glyph source. */
#include "text/font_image.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include "core/utf8.h"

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

/*
 * The codepoints of `characters` after the missing glyph's, and how many glyphs
 * they make with it. Why they are not a font's; NULL when they are.
 */
static const char *image_read_characters(rb_font_source *source, rb_string characters) {
    source->count = RB_FONT_GLYPH_MISSING + 1u;
    source->codepoints[RB_FONT_GLYPH_MISSING] = 0;
    const char *cursor = characters.data;
    const char *end = characters.data + characters.length;
    while (cursor < end) {
        const u32 codepoint = rb_utf8_next(&cursor, end);
        if (codepoint == RB_UTF8_REPLACEMENT) {
            return "its characters are not valid UTF-8, or U+FFFD is among them";
        }
        if (source->count == RB_FONT_MAX_GLYPHS) {
            return "its characters are more than the 255 a font can have";
        }
        for (u32 g = RB_FONT_GLYPH_MISSING + 1u; g < source->count; ++g) {
            if (source->codepoints[g] == codepoint) {
                return "one of its characters is listed twice";
            }
        }
        source->codepoints[source->count++] = codepoint;
    }
    return NULL;
}

const char *rb_font_image_source(rb_font_source *source, u8 *coverage, const rb_image *image,
                                 const rb_font_image_desc *desc) {
    const char *reason = image_read_characters(
        source, desc->characters.length != 0 ? desc->characters : RB_STRING(RB_FONT_ASCII));
    if (reason != NULL) {
        return reason;
    }
    const u32 rows = (source->count + RB_FONT_IMAGE_COLUMNS - 1u) / RB_FONT_IMAGE_COLUMNS;
    if (image->width % RB_FONT_IMAGE_COLUMNS != 0 || image->height % rows != 0) {
        return "its size is not that of 16 columns, and the rows its characters need, of equal "
               "cells";
    }
    const u32 width = image->width / RB_FONT_IMAGE_COLUMNS;
    const u32 height = image->height / rows;
    const u32 baseline = desc->baseline != 0 ? desc->baseline : height;
    if (baseline > height) {
        return "its baseline is below the cells";
    }
    const usize stride = (usize)image->width * 4;
    u32         space = RB_FONT_GLYPH_MISSING; /* where it is, if it is there */
    for (u32 i = 0; i < rows * RB_FONT_IMAGE_COLUMNS; ++i) {
        const image_cell cell = {.pixels = image->pixels +
                                           (usize)(i / RB_FONT_IMAGE_COLUMNS) * height * stride +
                                           (usize)(i % RB_FONT_IMAGE_COLUMNS) * width * 4,
                                 .stride = stride,
                                 .width = width,
                                 .height = height};
        u32              first;
        u32              ink = image_measure(&cell, &first);
        if (i >= source->count) {
            if (ink != 0) {
                return "something is drawn after the missing glyph's cell: a character is not "
                       "listed, or the background is not transparent";
            }
            continue;
        }
        /* The missing glyph is after the characters in the image, before them in the table. */
        const u32 g = i + 1 < source->count ? i + 1 : RB_FONT_GLYPH_MISSING;
        if (g != RB_FONT_GLYPH_MISSING && source->codepoints[g] == ' ') {
            space = g;
        }
        source->images[g] = (rb_glyph_image){ink, height, coverage};
        source->glyphs[g] =
            (rb_glyph){.offset = {0.0f, -(f32)baseline}, .advance = (f32)ink + (f32)desc->spacing};
        for (u32 y = 0; y < height; ++y) {
            for (u32 x = 0; x < ink; ++x) {
                *coverage++ = image_alpha(&cell, first + x, y);
            }
        }
    }

    if (source->images[RB_FONT_GLYPH_MISSING].width == 0) {
        return "the missing glyph's cell, after its last character, is empty: it is shown in place "
               "of the characters it does not have";
    }
    if (space != RB_FONT_GLYPH_MISSING) {
        if (source->images[space].width != 0) {
            return "the space's cell is not empty: the background must be transparent";
        }
        source->glyphs[space].advance = (f32)desc->space_width + (f32)desc->spacing;
    }
    for (u32 g = RB_FONT_GLYPH_MISSING + 1u; g < source->count; ++g) {
        if (g != space && source->images[g].width == 0) {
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
