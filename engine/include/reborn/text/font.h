/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Fonts: the images of the characters (glyphs) in one texture, the atlas, and
 * the metrics that place them.
 *
 *   rb_font *font = rb_font_create_builtin(rb_app_get_allocator(app), renderer);
 *   ...
 *   rb_glyph glyph = rb_font_get_glyph(font, 'A');
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){
 *       .rect = {pen_x + glyph.offset.x, baseline + glyph.offset.y,
 *                glyph.source.width, glyph.source.height},
 *       .texture = rb_font_get_atlas(font), .source = glyph.source, .color = white});
 *   pen_x += glyph.advance;
 *   ...
 *   rb_font_destroy(font);
 *
 * Most games draw strings with reborn/text/text.h instead, which does this for
 * every character. A font drawn by the game comes from rb_assets_load_font.
 *
 * Every value is in pixels at the font's own size, y pointing down: drawing at
 * another size multiplies them all by the same factor. The pen moves along the
 * baseline, the line letters sit on.
 *
 * The engine's font has only ASCII, a game's the characters the game lists. Any
 * other codepoint gives the missing glyph, in the engine's font an empty box.
 * Pointer parameters must not be NULL (RB_ASSERT in debug builds).
 */
#ifndef RB_TEXT_FONT_H
#define RB_TEXT_FONT_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/core/memory.h>
#include <reborn/renderer/renderer.h>

/**
 * The printable characters of ASCII in order, from the space (32) to ~ (126): a
 * literal, so that more can be written after it.
 *
 *   RB_STRING(RB_FONT_ASCII "àèéìòù")
 */
#define RB_FONT_ASCII                                                                              \
    " !\"#$%&'()*+,-./0123456789:;<=>?"                                                            \
    "@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_"                                                            \
    "`abcdefghijklmnopqrstuvwxyz{|}~"

/** The most characters a font has: ASCII and the accents of many languages. */
#define RB_FONT_MAX_CHARACTERS 255u

/** A font: its atlas and its glyphs. */
typedef struct rb_font rb_font;

/**
 * A character's image and where it goes:
 *
 *          offset.x
 *      pen ──►┌────────┐ ◄── top-left of the image: offset.y above the baseline
 *       ·     │  ▄▄▄   │
 *       ·     │ █   █  │
 *  ─────●─────│─█████──│──── baseline
 *       ├─────┴────────┴──► the next pen: pen + advance
 */
typedef struct rb_glyph {
    rb_rect source;  /* where its image is in the atlas, in the atlas's pixels; empty for a space */
    rb_vec2 offset;  /* from the pen on the baseline to the image's top-left; y < 0 is above */
    f32     advance; /* how far the pen moves after it */
} rb_glyph;

/** About the whole font, from the baseline. */
typedef struct rb_font_metrics {
    f32 ascent;   /* up to the top of the tallest letters, positive */
    f32 descent;  /* down to the bottom of the lowest ones (g, p, y), positive */
    f32 line_gap; /* extra space between lines: baselines are ascent + descent + line_gap apart */
} rb_font_metrics;

/**
 * Makes the engine's own 8x8 bitmap font: advance 8, ascent 7, descent 1, line
 * gap 2. Its atlas is read RB_TEXTURE_FILTER_NEAREST, so it stays sharp drawn 2,
 * 3, 4 times larger. At any time, inside `render` too.
 *
 * @param allocator the font's memory, until rb_font_destroy
 * @param renderer makes the atlas, and must outlive the font
 * @return NULL on failure (logged): out of memory, the atlas not created
 */
RB_API rb_font *rb_font_create_builtin(rb_allocator allocator, rb_renderer *renderer);

/**
 * Destroys the atlas texture and frees the font. Not inside `render`, as
 * rb_texture_destroy. NULL is ignored.
 */
RB_API void rb_font_destroy(rb_font *font);

/** The texture every glyph's `source` refers to. */
RB_API rb_texture rb_font_get_atlas(const rb_font *font);

/** The glyph for `codepoint`; the missing glyph if the font has none. */
RB_API rb_glyph rb_font_get_glyph(const rb_font *font, u32 codepoint);

/** The font's ascent, descent and line gap. */
RB_API rb_font_metrics rb_font_get_metrics(const rb_font *font);

#endif /* RB_TEXT_FONT_H */
