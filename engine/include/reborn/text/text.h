/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Text: strings drawn with a font, measured and aligned to a point.
 *
 *   rb_text_style title = {.font = font, .size = 32, .color = white,
 *                          .align_x = RB_TEXT_ALIGN_CENTER, .align_y = RB_TEXT_ALIGN_MIDDLE};
 *   rb_text_draw(renderer, 640, 360, &title, RB_STRING("GAME OVER"));   // centered on (640, 360)
 *
 *   // numbers: composed by the caller, in the frame arena
 *   rb_text_draw(renderer, 24, 24, &hud, rb_string_format(frame, "SCORE %u", points));
 *
 * Strings are UTF-8; a character the font lacks (a tab, say), or a broken
 * sequence, shows the font's missing glyph. Only '\n' is special: it starts a
 * new line. One glyph per character, left to right: no kerning, no wrapping.
 *
 * Sizes and positions are in the current space (rb_renderer_set_camera): window
 * pixels by default, world units through a camera. A bitmap font stays sharp in
 * pixels at a whole multiple of its own height, from a whole-pixel anchor: the
 * builtin font at 8, 16, 24, 32...
 *
 * Nothing is allocated or kept. Pointer parameters must not be NULL (RB_ASSERT
 * in debug builds).
 */
#ifndef RB_TEXT_TEXT_H
#define RB_TEXT_TEXT_H

#include <reborn/core/color.h>
#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>

/** Where each line sits horizontally relative to the anchor's x. */
typedef enum rb_text_align_x {
    RB_TEXT_ALIGN_LEFT,   /* starts at x */
    RB_TEXT_ALIGN_CENTER, /* its middle at x */
    RB_TEXT_ALIGN_RIGHT,  /* ends at x */
} rb_text_align_x;

/**
 * Where the block of lines sits vertically relative to the anchor's y. Measured
 * on the font's metrics, not on the characters present: "SCORE 9" and "score
 * 10" with the same anchor share their lines.
 */
typedef enum rb_text_align_y {
    RB_TEXT_ALIGN_TOP,      /* the block's top (the first line's ascent) at y */
    RB_TEXT_ALIGN_MIDDLE,   /* the block's middle at y */
    RB_TEXT_ALIGN_BASELINE, /* the first line's baseline at y */
    RB_TEXT_ALIGN_BOTTOM,   /* the block's bottom (the last line's descent) at y */
} rb_text_align_y;

/**
 * How text looks: one per kind of text, reused. `font` and `color` are always
 * given: left out of the initializer, the color is transparent. The alignment
 * left out is left and top.
 */
typedef struct rb_text_style {
    const rb_font *font;
    /*
     * The height of a line (the font's ascent + descent) in the current space:
     * 32 in pixels draws the 8x8 builtin font 4 times larger. Lines are
     * size * (ascent + descent + line_gap) / (ascent + descent) apart. 0 or
     * less draws nothing.
     */
    f32             size;
    rb_color        color;
    rb_text_align_x align_x;
    rb_text_align_y align_y;
} rb_text_style;

/**
 * Draws `text` anchored at (x, y) in the current space, on top of what was
 * drawn before. None draws nothing. Only inside `render`.
 */
RB_API void rb_text_draw(rb_renderer *renderer, f32 x, f32 y, const rb_text_style *style,
                         rb_string text);

/**
 * The block `text` covers when drawn with `style`: the widest line's width (the
 * sum of its advances, trailing spaces included) and the height from the first
 * line's top to the last one's bottom. An empty string, or none, is one empty
 * line: zero wide, one line high. At any time.
 *
 * @return (0, 0) when the style's size is 0 or less
 */
RB_API rb_vec2 rb_text_measure(const rb_text_style *style, rb_string text);

/**
 * The beginning of `text` that fits in `width`: all of it, or up to the first
 * character that would make its line wider. Never cut inside a character. At
 * any time.
 *
 * Shorter than `text` when something was left out: the caller shows it its own
 * way, with "..." for one.
 *
 * @param width in the current space, as the style's size
 * @return a part of `text`, whose characters it shares: it lasts as long
 */
RB_API rb_string rb_text_fit(const rb_text_style *style, rb_string text, f32 width);

/**
 * The scale for text drawn in window pixels, such as a HUD: the window's height
 * divided by `design_height`, rounded down, at least 1. Sizes written in font
 * pixels are multiplied by it.
 *
 * It grows with the window, so the text keeps its share of the screen, but only
 * in whole steps: a bitmap font is sharp only when each of its pixels covers a
 * whole number of window pixels. With 180 the common heights are exact
 * multiples: x4 at 720, x5 at 900, x6 at 1080, x12 at 2160; in between, the
 * step below (1079 is x5).
 *
 *   f32 unit = rb_text_pixel_scale(target.y, 180.0f);
 *   rb_text_style hud = {.font = font, .size = 8.0f * unit, .color = white};
 *
 * @param pixel_height 0 or less (on Windows, a window shrunk to its title bar)
 *     gives 1
 * @param design_height above 0 (RB_ASSERT)
 */
RB_API f32 rb_text_pixel_scale(f32 pixel_height, f32 design_height);

#endif /* RB_TEXT_TEXT_H */
