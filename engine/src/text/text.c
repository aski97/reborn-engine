/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Text: laid out from the font's glyphs, drawn with the renderer's public functions. */
#include "text/text_internal.h"

#include <math.h>

#include <reborn/core/assert.h>

#include "core/utf8.h"

/* From the font's own pixels to the current space; 0 for a size that draws nothing. */
static f32 text_factor(const rb_text_style *style) {
    rb_font_metrics metrics = rb_font_get_metrics(style->font);
    f32             height = metrics.ascent + metrics.descent;
    if (style->size <= 0.0f || height <= 0.0f) {
        return 0.0f;
    }
    return style->size / height;
}

/*
 * The width of the line starting at `line`, in the font's pixels; *end
 * receives where it stops: at its '\n' or at `text_end`.
 */
static f32 text_line_width(const rb_font *font, const char *line, const char *text_end,
                           const char **end) {
    f32         width = 0.0f;
    const char *cursor = line;
    while (cursor != text_end && *cursor != '\n') {
        width += rb_font_get_glyph(font, rb_utf8_next(&cursor, text_end)).advance;
    }
    *end = cursor;
    return width;
}

/* The text's size in the font's pixels, and its lines: for measuring and vertical alignment. */
static rb_vec2 text_block(const rb_font *font, rb_string text, u32 *lines) {
    rb_font_metrics metrics = rb_font_get_metrics(font);
    f32             widest = 0.0f;
    u32             count = 0;
    const char     *cursor = text.data;
    const char     *text_end = text.data + text.length;
    for (;;) {
        const char *end;
        f32         width = text_line_width(font, cursor, text_end, &end);
        widest = width > widest ? width : widest;
        ++count;
        if (end == text_end) {
            break;
        }
        cursor = end + 1; /* past the '\n' */
    }
    *lines = count;
    f32 line_height = metrics.ascent + metrics.descent;
    return (rb_vec2){widest, (f32)count * line_height + (f32)(count - 1) * metrics.line_gap};
}

/* None is an empty text here: past this point there is always an address to walk from. */
static rb_string text_or_empty(rb_string text) {
    return text.data != NULL ? text : RB_STRING("");
}

rb_vec2 rb_text_measure(const rb_text_style *style, rb_string text) {
    RB_ASSERT(style != NULL);
    RB_ASSERT(style->font != NULL);
    f32 factor = text_factor(style);
    if (factor == 0.0f) {
        return (rb_vec2){0.0f, 0.0f};
    }
    u32 lines;
    return rb_vec2_scale(text_block(style->font, text_or_empty(text), &lines), factor);
}

rb_string rb_text_fit(const rb_text_style *style, rb_string text, f32 width) {
    RB_ASSERT(style != NULL);
    RB_ASSERT(style->font != NULL);
    f32 factor = text_factor(style);
    if (text.data == NULL || factor == 0.0f) {
        return text; /* nothing is drawn: it fits */
    }
    f32         line = 0.0f;
    const char *cursor = text.data;
    const char *text_end = text.data + text.length;
    while (cursor != text_end) {
        const char *character = cursor;
        u32         codepoint = rb_utf8_next(&cursor, text_end);
        if (codepoint == '\n') {
            line = 0.0f;
            continue;
        }
        line += rb_font_get_glyph(style->font, codepoint).advance;
        /* Scaled after the sum, as rb_text_measure does: a text fits its own measure. */
        if (line * factor > width) {
            return rb_string_slice(text, 0, (usize)(character - text.data));
        }
    }
    return text;
}

void rb_text_layout(const rb_text_style *style, f32 x, f32 y, rb_string text, rb_text_emit_fn emit,
                    void *context) {
    RB_ASSERT(style != NULL);
    RB_ASSERT(style->font != NULL);
    RB_ASSERT(emit != NULL);
    const rb_font *font = style->font;
    f32            factor = text_factor(style);
    if (factor == 0.0f) {
        return;
    }
    text = text_or_empty(text);
    rb_font_metrics metrics = rb_font_get_metrics(font);

    /* The whole block is measured first: middle and bottom depend on how many lines follow. */
    u32 lines;
    f32 height = text_block(font, text, &lines).y * factor;
    f32 top = y;
    switch (style->align_y) {
    case RB_TEXT_ALIGN_TOP:
        break;
    case RB_TEXT_ALIGN_MIDDLE:
        top = y - height * 0.5f;
        break;
    case RB_TEXT_ALIGN_BASELINE:
        top = y - metrics.ascent * factor;
        break;
    case RB_TEXT_ALIGN_BOTTOM:
        top = y - height;
        break;
    }

    f32         baseline = top + metrics.ascent * factor;
    f32         line_step = (metrics.ascent + metrics.descent + metrics.line_gap) * factor;
    const char *cursor = text.data;
    const char *text_end = text.data + text.length;
    for (;;) {
        /* Each line is measured before it is placed: its own width sets where it starts. */
        const char *end;
        f32         width = text_line_width(font, cursor, text_end, &end) * factor;
        f32         pen = style->align_x == RB_TEXT_ALIGN_CENTER  ? x - width * 0.5f
                          : style->align_x == RB_TEXT_ALIGN_RIGHT ? x - width
                                                                  : x;
        while (cursor != end) {
            rb_glyph glyph = rb_font_get_glyph(font, rb_utf8_next(&cursor, text_end));
            /* A space has no image: only the pen moves. */
            if (glyph.source.width > 0.0f && glyph.source.height > 0.0f) {
                rb_rect dest = {pen + glyph.offset.x * factor, baseline + glyph.offset.y * factor,
                                glyph.source.width * factor, glyph.source.height * factor};
                emit(context, dest, glyph.source);
            }
            pen += glyph.advance * factor;
        }
        if (end == text_end) {
            break;
        }
        cursor = end + 1;
        baseline += line_step;
    }
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

typedef struct text_draw_context {
    rb_renderer *renderer;
    rb_texture   atlas;
    rb_color     color;
} text_draw_context;

static void text_draw_glyph(void *context, rb_rect dest, rb_rect source) {
    const text_draw_context *draw = context;
    rb_renderer_draw_sprite(
        draw->renderer,
        &(rb_sprite){.rect = dest, .texture = draw->atlas, .source = source, .color = draw->color});
}

void rb_text_draw(rb_renderer *renderer, f32 x, f32 y, const rb_text_style *style, rb_string text) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT(style != NULL);
    RB_ASSERT(style->font != NULL);
    text_draw_context context = {renderer, rb_font_get_atlas(style->font), style->color};
    rb_text_layout(style, x, y, text, text_draw_glyph, &context);
}

/* ============================================================================
 * HUD scale
 * ========================================================================== */

f32 rb_text_pixel_scale(f32 pixel_height, f32 design_height) {
    RB_ASSERT(design_height > 0.0f);
    /*
     * floorf, not a cast to an integer: the fraction goes (a scale of 3.9
     * would make the font's pixels uneven), and no height, however large or
     * NaN, makes the conversion undefined. NaN fails the test and gives 1.
     */
    f32 scale = floorf(pixel_height / design_height);
    return scale >= 1.0f ? scale : 1.0f;
}
